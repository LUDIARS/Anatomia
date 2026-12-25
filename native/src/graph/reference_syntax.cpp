#include "graph/reference_syntax.hpp"

#include "dag/ast_utils.hpp"

#include <lapilli/text.hpp>

#include <algorithm>
#include <map>
#include <set>
#include <utility>

namespace anatomia::graph {
namespace {
using dag::detail::field;
using dag::detail::first_named;
using dag::detail::is;
using Syntax = SourceReferenceSyntax;
using Targets = std::vector<AnchorId>;
using Names = std::vector<std::string>;

bool function(const AstNode* node) {
    return is(node, {"function_declaration", "function_expression", "arrow_function",
                     "method_definition"});
}
const AstNode* fallback(const AstNode* preferred, const AstNode* other) {
    return preferred ? preferred : other;
}

// Follow binding positions in destructuring, ignoring type annotations and member writes.
Names pattern_names(const AstNode* pattern) {
    Names names;
    AstNode::Children stack{pattern};
    while (!stack.empty()) {
        const auto* node = stack.back();
        stack.pop_back();
        if (!node || is(node, {"type_annotation", "predefined_type", "type_identifier",
                               "member_expression", "subscript_expression"}))
            continue;
        if (is(node, {"identifier", "shorthand_property_identifier_pattern"}))
            names.push_back(node->text);
        else if (node->type == "pair_pattern")
            stack.push_back(field(node, "value"));
        else if (is(node, {"assignment_pattern", "object_assignment_pattern"}))
            stack.push_back(field(node, "left"));
        else
            stack.insert(stack.end(), node->named_children.rbegin(), node->named_children.rend());
    }
    return names;
}

// Match the fixed grammar prefixes using ECMAScript whitespace and ASCII word boundaries.
bool word(std::string_view text, std::string_view key) {
    if (!text.starts_with(key)) return false;
    if (text.size() == key.size()) return true;
    const char next = text[key.size()];
    return !((next >= '0' && next <= '9') || (next >= 'A' && next <= 'Z') ||
             (next >= 'a' && next <= 'z') || next == '_');
}
bool spaced(std::string_view text, std::string_view first, std::string_view second) {
    if (!text.starts_with(first)) return false;
    text.remove_prefix(first.size());
    const auto rest = lapilli::text::js_trim_start(text);
    return rest.size() < text.size() && (second.empty() || word(rest, second));
}
bool loop_binding(std::string_view text) {
    if (!text.starts_with("for")) return false;
    auto rest = lapilli::text::js_trim_start(text.substr(3));
    if (rest.starts_with("await")) rest = lapilli::text::js_trim_start(rest.substr(5));
    if (!rest.starts_with('(')) return false;
    rest = lapilli::text::js_trim_start(rest.substr(1));
    return word(rest, "const") || word(rest, "let") || word(rest, "var");
}

// Default and namespace imports shadow lexical names but supply no direct target.
void bind_other_imports(Syntax& syntax, const AstNode& node, std::size_t scope) {
    for (const auto* clause : node.named_children) {
        if (!is(clause, {"import_clause"})) continue;
        for (const auto* child : clause->named_children) {
            if (is(child, {"identifier"}))
                syntax.bindings.push_back({scope, child->text, {}, std::nullopt});
            if (is(child, {"namespace_import"})) {
                for (const auto* id : child->named_children)
                    if (is(id, {"identifier"}))
                        syntax.bindings.push_back({scope, id->text, {}, std::nullopt});
            }
        }
    }
}

// Only a named value export can introduce a cross-file reference target.
void module_statement(Syntax& syntax, const AstNode& node, std::size_t scope) {
    const bool importing = node.type == "import_statement";
    const auto* literal = field(&node, "source");
    const auto source = literal ? lapilli::text::js_slice(literal->text, 1, -1) : std::string{};
    const bool type_only = spaced(node.text, importing ? "import" : "export", "type");
    for (const auto* spec :
         node.descendants_of_type(importing ? "import_specifier" : "export_specifier")) {
        const auto* name = field(spec, "name");
        const auto* alias = fallback(field(spec, "alias"), name);
        if (!alias || !name) continue;
        const bool skip = type_only || spaced(spec->text, "type", "");
        std::optional<Syntax::Import> from;
        if (!skip && !source.empty()) from = Syntax::Import{source, name->text};
        if (importing)
            syntax.bindings.push_back({scope, alias->text, {}, from});
        else if (!skip) {
            auto binding = name->text;
            if (from) {
                binding = "#export:" + std::to_string(syntax.exports.size());
                syntax.bindings.push_back({0, binding, {}, from});
            }
            syntax.exports.push_back({alias->text, binding});
        }
    }
    if (importing) bind_other_imports(syntax, node, scope);
}

struct Visit {
    const AstNode* node = nullptr;
    std::size_t scope = 0;
    std::optional<AnchorId> owner;
};

class CollectorView {
public:
    explicit CollectorView(std::span<const FunctionNode> functions) : functions_(functions) {
        syntax_.scopes.push_back({std::nullopt, std::nullopt});
    }

    // Resolve writes and parser recovery only after all lexical scopes are known.
    Syntax extract(const dag::Tree& tree) {
        std::vector<Visit> pending{{&tree.root_node(), 0, std::nullopt}};
        while (!pending.empty()) {
            auto current = std::move(pending.back());
            pending.pop_back();
            declaration(current);
            enter_scope(current);
            collect(current);
            const auto& children = current.node->named_children;
            for (auto it = children.rbegin(); it != children.rend(); ++it) {
                if (*it) pending.push_back({*it, current.scope, current.owner});
            }
        }
        check_recovery(tree);
        for (const auto& [scope, names] : mutations_)
            for (const auto& name : names) invalidate(scope, name);
        return std::move(syntax_);
    }

private:
    std::span<const FunctionNode> functions_;
    Syntax syntax_;
    std::map<const AstNode*, std::size_t> scopes_;
    std::set<std::size_t> function_scopes_{0};
    std::vector<std::pair<std::size_t, Names>> mutations_;

    Targets at(const AstNode* node) const {
        Targets targets;
        for (const auto& fn : functions_) {
            const auto& start = fn.source_range.start;
            if (fn.id && start.line == node->start_position.row &&
                start.column == node->start_position.column)
                targets.push_back(*fn.id);
        }
        return targets;
    }
    void bind(std::size_t scope, const AstNode* pattern, const Targets& targets = Targets{}) {
        for (const auto& name : pattern_names(pattern))
            syntax_.bindings.push_back({scope, name, targets, std::nullopt});
    }
    // Bind the declaration in the outer scope before visiting its parameters or body.
    void declaration(const Visit& current) {
        const auto* node = current.node;
        if (!is(node, {"function_declaration", "class_declaration"})) return;
        const auto* name = field(node, "name");
        if (!name) return;
        Targets targets;
        if (node->type == "function_declaration")
            targets = at(node);
        else
            for (const auto& fn : functions_) {
                if (fn.id && fn.name == "constructor" && fn.enclosing_type == name->text &&
                    fn.source_range.start.line >= node->start_position.row &&
                    fn.source_range.end.line <= node->end_position.row)
                    targets.push_back(*fn.id);
            }
        syntax_.bindings.push_back({current.scope, name->text, std::move(targets), std::nullopt});
        if (is(node->parent, {"export_statement"}) &&
            !spaced(node->parent->text, "export", "default"))
            syntax_.exports.push_back({name->text, name->text});
    }
    // An unanchored function still starts a new scope and clears the outer owner.
    void enter_scope(Visit& current) {
        const auto* node = current.node;
        if (!function(node) && !is(node, {"statement_block", "class_body", "catch_clause",
                                          "for_statement", "for_in_statement"}))
            return;
        syntax_.scopes.push_back({current.scope, std::nullopt});
        current.scope = syntax_.scopes.size() - 1;
        scopes_[node] = current.scope;
        if (node->type == "catch_clause") bind(current.scope, field(node, "parameter"));
        if (!function(node)) return;
        function_scopes_.insert(current.scope);
        auto owners = at(node);
        current.owner = owners.empty() ? std::nullopt : std::optional{owners.front()};
        const auto* params = fallback(field(node, "parameters"), field(node, "parameter"));
        if (is(params, {"formal_parameters"})) {
            for (const auto* param : params->named_children)
                bind(current.scope,
                     fallback(field(param, "pattern"), fallback(field(param, "name"), param)));
        } else
            bind(current.scope, params);
        if (node->type == "function_expression") bind(current.scope, field(node, "name"), owners);
    }
    // var is function-scoped even when nested under a statement block.
    void variable(const AstNode* node, std::size_t scope) {
        auto target = scope;
        if (is(node->parent, {"variable_declaration"})) {
            while (!function_scopes_.contains(target))
                target = syntax_.scopes[target].parent.value_or(0);
        }
        const auto* value = field(node, "value");
        const auto* name = field(node, "name");
        bind(target, name, function(value) ? at(value) : Targets{});
        if (is(name, {"identifier"}) && node->parent &&
            is(node->parent->parent, {"export_statement"}))
            syntax_.exports.push_back({name->text, name->text});
    }
    // Record identifier arguments as callback references separately from calls.
    void invocation(const Visit& current) {
        const auto* node = current.node;
        const auto scope = current.scope;
        const auto record = [&](const AstNode* id, ReferenceKind kind) {
            if (is(id, {"identifier"}))
                syntax_.references.push_back({scope, id->text, kind, id->start_position.row,
                                              id->start_position.column, current.owner});
        };
        const bool construct = node->type == "new_expression";
        record(field(node, construct ? "constructor" : "function"),
               construct ? ReferenceKind::Constructor : ReferenceKind::Call);
        if (const auto* args = field(node, "arguments"))
            for (const auto* arg : args->named_children)
                record(arg, ReferenceKind::CallbackReference);
    }
    // Capture only written identifiers and direct references, in source order.
    void collect(const Visit& current) {
        const auto* node = current.node;
        const auto scope = current.scope;
        if (node->type == "variable_declarator") {
            variable(node, scope);
        } else if (node->type == "for_in_statement") {
            const auto* left = field(node, "left");
            if (loop_binding(node->text))
                bind(scope, left);
            else
                mutations_.emplace_back(scope, pattern_names(left));
        } else if (is(node, {"import_statement", "export_statement"}))
            module_statement(syntax_, *node, scope);
        else if (is(node, {"call_expression", "new_expression"})) {
            invocation(current);
        } else if (is(node, {"assignment_expression", "augmented_assignment_expression"}))
            mutations_.emplace_back(scope, pattern_names(field(node, "left")));
        else if (node->type == "update_expression")
            mutations_.emplace_back(
                scope, pattern_names(fallback(field(node, "argument"), first_named(node))));
    }
    // Mark the nearest damaged scope unless the error lies inside an erased type annotation.
    void check_recovery(const dag::Tree& tree) {
        AstNode::Children stack{&tree.root_node()};
        while (!stack.empty()) {
            const auto* node = stack.back();
            stack.pop_back();
            if (!node) continue;
            stack.insert(stack.end(), node->children.begin(), node->children.end());
            const auto* meta = tree.node_info(*node);
            if (node->type != "ERROR" && !(meta && meta->is_missing)) continue;
            std::optional<std::size_t> scope;
            auto* ancestor = node;
            for (; ancestor && ancestor->type != "type_annotation"; ancestor = ancestor->parent) {
                if (!scope && scopes_.contains(ancestor)) scope = scopes_.at(ancestor);
            }
            if (!ancestor) syntax_.scopes[scope.value_or(0)].uncertain = true;
        }
    }
    // Clear all bindings of a mutated name in the first scope that declares it.
    void invalidate(std::size_t start, const std::string& name) {
        for (std::optional<std::size_t> scope = start; scope;
             scope = syntax_.scopes[*scope].parent) {
            bool found = false;
            for (auto& binding : syntax_.bindings) {
                if (binding.scope != *scope || binding.name != name) continue;
                found = true;
                binding.targets.clear();
                binding.imported.reset();
            }
            if (found) return;
        }
    }
};
} // namespace
SourceReferenceSyntax extract_reference_syntax(const dag::Tree& tree,
                                               std::span<const FunctionNode> functions) {
    return CollectorView(functions).extract(tree);
}
} // namespace anatomia::graph
