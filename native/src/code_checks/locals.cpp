// @spec C++ code-level static checks
#include "code_checks/locals.hpp"

#include "code_checks/query.hpp"

#include <algorithm>
#include <functional>

namespace anatomia::code_checks {
namespace {
using namespace query;
// Borrow only lvalues. The declaration itself is the fallback scope on a recovered tree.
std::reference_wrapper<const AstNode> scope_of(std::reference_wrapper<const AstNode> owner) {
    const AstNode& declaration = owner;
    for (const auto* node = declaration.parent; node; node = node->parent)
        if (has_type(node, {"compound_statement", "for_statement", "for_range_loop", "if_statement",
                            "while_statement", "switch_statement"}))
            return *node;
    return owner;
}
bool has_specifier(const AstNode& node, std::string_view type, std::string_view text) {
    return std::ranges::any_of(node.named_children, [&](const auto* child) {
        return child->type == type && child->text == text;
    });
}
const AstNode* nested_shape(const AstNode& node) {
    if (const auto* child = node.child_for_field_name("declarator")) {
        return child;
    }
    for (const auto* child : node.named_children)
        if (child->type == "identifier" || child->type.ends_with("_declarator")) return child;
    return nullptr;
}
// A condition declaration holds its initializer directly under the declaration.
void set_shape(LocalVariable& local, const AstNode& declarator) {
    const AstNode& declaration = local.declaration;
    local.is_initialized = declaration.child_for_field_name("value") != nullptr;
    for (const auto* node = &declarator; node && node->type != "identifier";
         node = nested_shape(*node)) {
        if (node->type == "init_declarator") local.is_initialized = true;
        if (node->type == "reference_declarator") local.is_reference = true;
        if (node->type == "pointer_declarator") local.is_pointer = true;
        if (node->type == "array_declarator") local.is_array = true;
    }
}
void append_declaration(std::vector<LocalVariable>& result, const AstNode& node) {
    const auto declarators = node.children_for_field_name("declarator");
    for (const auto* declarator : declarators) {
        const auto* id = declared_identifier(declarator);
        if (!id || declarator->type == "function_declarator") continue;
        LocalVariable local{id->text, *id, node, scope_of(node),
                            std::string(node_text(node.child_for_field_name("type")))};
        local.is_static = has_specifier(node, "storage_class_specifier", "static");
        local.is_const = has_specifier(node, "type_qualifier", "const") ||
                         has_specifier(node, "type_qualifier", "constexpr");
        local.siblings = declarators.size();
        set_shape(local, *declarator);
        result.push_back(std::move(local));
    }
}
} // namespace
const LocalVariable* resolve_local(std::span<const LocalVariable> locals, const AstNode& use) {
    const LocalVariable* best = nullptr;
    std::size_t latest_scope = 0;
    for (const auto& local : locals) {
        const AstNode& id = local.identifier;
        const AstNode& scope = local.scope;
        if (local.name != use.text || id.start_index > use.start_index) continue;
        if (latest_scope > scope.start_index || !contains(scope, use)) continue;
        latest_scope = scope.start_index;
        best = &local;
    }
    return best;
}
SyntaxNodes uses_of(const LocalVariable& local, std::span<const LocalVariable> locals) {
    auto uses = identifier_uses(local.scope, local.name);
    std::erase_if(uses, [&](const auto* use) {
        return !query::ends_before(local.declaration, *use) ||
               resolve_local(locals, *use) != &local;
    });
    return uses;
}
std::vector<LocalVariable> local_variables(const AstNode& function) {
    std::vector<LocalVariable> result;
    if (const auto* body = function.child_for_field_name("body")) {
        for (const auto* node : body->descendants_of_type("declaration"))
            if (!inside_nested_lambda(*node, function)) append_declaration(result, *node);
    }
    return result;
}
} // namespace anatomia::code_checks
