// @spec C++ code-level static checks
#include "code_checks/rules/memory.hpp"

#include "code_checks/evidence.hpp"
#include "code_checks/locals.hpp"

#include <array>
#include <set>
namespace anatomia::code_checks {
namespace {
using namespace query;
constexpr auto kCategory = CheckCategory::Memory;

using Locals = std::span<const LocalVariable>;
using Findings = std::vector<RawFinding>;

void report_ownership(Findings& out, const AstNode& node, const std::string& rule,
                      std::string message) {
    out.push_back(
        make_finding(kCategory, "memory/" + rule, node, std::move(message), symbol_at(node)));
}
std::string_view callee_name(const AstNode& call) {
    const auto* target = call.child_for_field_name("function");
    if (has_type(target, {"identifier"})) return target->text;
    if (has_type(target, {"qualified_identifier", "template_function"}))
        return node_text(optional_field(target, "name"));
    return {};
}
void check_call(Findings& out, const AstNode& node) {
    const auto name = callee_name(node);
    constexpr std::array<std::string_view, 6> kAllocators{"malloc", "calloc", "realloc",
                                                          "free",   "strdup", "aligned_alloc"};
    if (std::ranges::find(kAllocators, name) != kAllocators.end())
        report_ownership(
            out, node, "c-allocation",
            "`" + std::string(name) + "` manages memory by hand; use a container or smart pointer");
    if (name == "reinterpret_cast" || name == "const_cast")
        report_ownership(
            out, node, "unsafe-cast",
            "`" + std::string(name) + "` bypasses the type system (Rust would require `unsafe`)");
}
void check_ownership(Findings& out, const AstNode& node) {
    if (node.type == "new_expression" && !node.child_for_field_name("placement"))
        report_ownership(
            out, node, "raw-new",
            "`new` hands out an owning raw pointer; use std::make_unique / std::make_shared or a "
            "container");
    if (node.type == "delete_expression")
        report_ownership(
            out, node, "raw-delete",
            "manual `delete` frees memory outside RAII; let a smart pointer or container own it");
    if (node.type == "call_expression") check_call(out, node);
    if (node.type == "cast_expression" &&
        node_text(node.child_for_field_name("type")).contains('*'))
        report_ownership(out, node, "unsafe-cast",
                         "C-style cast to a pointer type reinterprets memory unchecked");
}
const AstNode* moved_name(const AstNode& call) {
    const auto* target = call.child_for_field_name("function");
    if (!has_type(target, {"qualified_identifier"}) ||
        node_text(optional_field(target, "scope")) != "std" ||
        node_text(optional_field(target, "name")) != "move")
        return nullptr;
    const auto* args = call.child_for_field_name("arguments");
    if (!args || args->named_children.size() != 1) return nullptr;
    const auto* arg = first_named(args);
    return has_type(arg, {"identifier"}) ? arg : nullptr;
}
bool resets_binding(const AstNode& use) {
    const auto* parent = use.parent;
    if (has_type(parent, {"assignment_expression"})) return optional_field(parent, "left") == &use;
    if (!has_type(parent, {"field_expression"}) || optional_field(parent, "argument") != &use ||
        !has_type(parent->parent, {"call_expression"}))
        return false;
    constexpr std::array<std::string_view, 5> kMethods{"clear", "reset", "assign", "emplace",
                                                       "swap"};
    return std::ranges::find(kMethods, node_text(optional_field(parent, "field"))) !=
           kMethods.end();
}
// Opposite arms of a single if cannot execute together.
bool exclusive_branches(const AstNode& call, const AstNode& use) {
    for (const auto* parent = call.parent; parent; parent = parent->parent) {
        if (parent->type != "if_statement") continue;
        const auto* yes = optional_field(parent, "consequence");
        const auto* no = optional_field(parent, "alternative");
        if (!yes || !no) continue;
        if ((contains(*yes, call) && contains(*no, use)) ||
            (contains(*no, call) && contains(*yes, use)))
            return true;
    }
    return false;
}
const AstNode* next_named(const AstNode& node) {
    if (!node.parent) return nullptr;
    const auto& siblings = node.parent->named_children;
    const auto found = std::ranges::find(siblings, &node);
    if (found == siblings.end() || std::next(found) == siblings.end()) return nullptr;
    return *std::next(found);
}
bool inside_try(const AstNode& node) {
    constexpr std::array<std::string_view, 1> kTypes{"try_statement"};
    return closest(node, kTypes) != nullptr;
}
// Only statements completed before this use can end the current path.
bool leaves_block(const AstNode& call, const AstNode& use) {
    const auto* statement = &call;
    while (statement) {
        if (statement->type == "return_statement")
            return ends_before(*statement, use) && !inside_try(*statement);
        if (has_type(statement->parent, {"compound_statement"})) break;
        statement = statement->parent;
    }
    if (!statement) return false;
    for (const auto* next = next_named(*statement); next && ends_before(*next, use);
         next = next_named(*next))
        if (has_type(next, {"return_statement", "throw_statement", "break_statement",
                            "continue_statement", "goto_statement"}))
            return true;
    return false;
}
// A local re-created by the next iteration cannot establish an exclusion.
bool stable_flag(const LocalVariable& flag) {
    if (flag.type_text != "bool" || flag.siblings != 1 || flag.is_reference || flag.is_static ||
        flag.is_pointer || flag.is_array)
        return false;
    if (!has_type(optional_field(flag.identifier.get().parent, "value"), {"true", "false"}))
        return false;
    for (const auto* node = flag.declaration.get().parent;
         node && node->type != "function_definition"; node = node->parent) {
        if (!is_loop(node)) continue;
        const auto* init = optional_field(node, "initializer");
        if (!init || !contains(*init, flag.declaration)) return false;
    }
    return true;
}
const AstNode* following_assignment(const AstNode& call) {
    constexpr std::array<std::string_view, 1> kTypes{"expression_statement"};
    const auto* statement = closest(call, kTypes);
    if (!statement || !has_type(statement->parent, {"compound_statement"})) return nullptr;
    const auto* next = next_named(*statement);
    if (!has_type(next, {"expression_statement"})) return nullptr;
    const auto* write = first_named(next);
    if (!has_type(write, {"assignment_expression"}) ||
        node_text(optional_field(write, "operator")) != "=")
        return nullptr;
    return write;
}
// Reject reads that might change the flag or provide an alias to it.
bool exclude_untaken(SyntaxNodes& result, const AstNode* read, const AstNode& write, bool value) {
    const bool negated = has_type(read->parent, {"unary_expression"}) &&
                         node_text(optional_field(read->parent, "operator")) == "!";
    const auto* test = negated ? read->parent : read;
    const auto* condition = test->parent;
    if (!has_type(condition, {"condition_clause"}) || optional_field(condition, "value") != test)
        return false;
    const auto* branch = condition->parent;
    if (!has_type(branch, {"if_statement"})) return false;
    if (!ends_before(write, *branch)) return true;
    const bool taken = negated != (value);
    if (const auto* arm = optional_field(branch, taken ? "alternative" : "consequence"))
        result.push_back(arm);

    return true;
}
// Reject the entire proof if any read is more than a direct if(flag) or if(!flag).
SyntaxNodes excluded_arms(const AstNode& call, Locals locals) {
    const auto* write = following_assignment(call);
    const auto* left = optional_field(write, "left");
    const auto* value = optional_field(write, "right");
    if (!has_type(left, {"identifier"}) || !has_type(value, {"true", "false"}) || inside_try(call))
        return {};
    const auto* flag = resolve_local(locals, *left);
    if (!flag || !stable_flag(*flag)) return {};
    SyntaxNodes result;
    for (const auto* read : uses_of(*flag, locals)) {
        if (read == left) continue;
        if (!exclude_untaken(result, read, *write, value->type == "true")) return {};
    }
    return result;
}
// The range declarator shadows a local in the body, but not in the initializer.
const AstNode* binding_at(Locals locals, const AstNode& use) {
    const auto* local = resolve_local(locals, use);
    for (const auto* parent = use.parent; parent && (!local || parent != &local->scope.get());
         parent = parent->parent) {
        if (parent->type != "for_range_loop") continue;
        const auto* id = declared_identifier(optional_field(parent, "declarator"));
        const auto* body = optional_field(parent, "body");
        if (id && id->text == use.text && (id == &use || (body && contains(*body, use)))) return id;
    }
    return local ? &local->identifier.get() : nullptr;
}
// Stop on the first reachable use, reset or early exit for this binding.
void check_move(Findings& out, const AstNode& fn, const AstNode& call, Locals locals) {
    const auto* moved = moved_name(call);
    if (!moved || inside_nested_lambda(call, fn)) return;
    const auto excluded = excluded_arms(call, locals);
    const auto* origin = binding_at(locals, *moved);
    for (const auto* use : identifier_uses(*fn.child_for_field_name("body"), moved->text)) {
        if (!ends_before(call, *use) || inside_nested_lambda(*use, fn) ||
            binding_at(locals, *use) != origin)
            continue;
        if (leaves_block(call, *use)) break;
        if (exclusive_branches(call, *use) ||
            std::ranges::any_of(excluded, [&](const auto* arm) { return contains(*arm, *use); }))
            continue;
        if (resets_binding(*use)) break;
        out.push_back(make_finding(kCategory, "memory/use-after-move", *use,
                                   "`" + moved->text + "` is used after std::move (line " +
                                       std::to_string(position(call).line) +
                                       "); a moved-from value has no owner",
                                   function_name(fn)));
        break;
    }
}
std::set<std::string> owned_names(const AstNode& fn, Locals locals) {
    std::set<std::string> owned;
    for (const auto& local : locals)
        if (!local.is_static && !local.is_reference && !local.is_pointer) owned.insert(local.name);
    for (const auto* param : parameters(fn)) {
        const auto* declarator = optional_field(param, "declarator");
        if (has_type(declarator, {"identifier"})) owned.insert(declarator->text);
    }
    return owned;
}
// Only direct names whose storage belongs to this frame participate.
void check_returns(Findings& out, const AstNode& fn, Locals locals) {
    const auto* decl = fn.child_for_field_name("declarator");
    if (!has_type(decl, {"pointer_declarator", "reference_declarator"})) return;
    const bool pointer = decl->type == "pointer_declarator";
    const std::string kind = pointer ? "pointer" : "reference";
    const auto owned = owned_names(fn, locals);
    for (const auto* ret :
         fn.child_for_field_name("body")->descendants_of_type("return_statement")) {
        if (inside_nested_lambda(*ret, fn)) continue;
        const auto* target = first_named(ret);
        if (pointer) {
            if (!has_type(target, {"pointer_expression"}) || node_text(target->child(0)) != "&")
                continue;
            target = optional_field(target, "argument");
        }
        if (has_type(target, {"identifier"}) && owned.contains(target->text))
            out.push_back(make_finding(kCategory, "memory/dangling-return", *ret,
                                       "returns a " + kind + " to `" + target->text +
                                           "`, which is destroyed when the function returns",
                                       function_name(fn)));
    }
}
Findings check_memory_rules(const CheckedSource& source, const CodeCheckThresholds&) {
    Findings out;
    for (const auto* node : walk(source.root)) check_ownership(out, *node);
    for (const auto* fn : function_definitions(source.root)) {
        const auto locals = local_variables(*fn);
        for (const auto* call : optional_field(fn, "body")->descendants_of_type("call_expression"))
            check_move(out, *fn, *call, locals);
        check_returns(out, *fn, locals);
    }
    return out;
}
} // namespace
const CheckFamily memory_family{.category = kCategory,
                                .rules = {{"memory/raw-new", Severity::Error},
                                          {"memory/raw-delete", Severity::Error},
                                          {"memory/c-allocation", Severity::Error},
                                          {"memory/use-after-move", Severity::Error},
                                          {"memory/dangling-return", Severity::Error},
                                          {"memory/unsafe-cast", Severity::Warning}},
                                .check = check_memory_rules};
} // namespace anatomia::code_checks
