// @spec C++ code-level static checks
#include "code_checks/syntax.hpp"

#include "code_checks/query.hpp"

#include <algorithm>
#include <array>

namespace anatomia::code_checks {
using namespace query;
SyntaxNodes walk(const AstNode& root) {
    SyntaxNodes result;
    SyntaxNodes stack{&root};
    while (!stack.empty()) {
        const auto* current = stack.back();
        stack.pop_back();
        if (!current) continue;
        result.push_back(current);
        stack.insert(stack.end(), current->children.rbegin(), current->children.rend());
    }
    return result;
}
SyntaxNodes nodes_of_type(const AstNode& root, std::span<const std::string_view> types) {
    auto nodes = walk(root);
    std::erase_if(nodes, [&](const auto* node) {
        return std::ranges::find(types, node->type) == types.end();
    });
    return nodes;
}
SyntaxNodes function_definitions(const AstNode& root) {
    constexpr std::array<std::string_view, 1> kTypes{"function_definition"};
    auto nodes = nodes_of_type(root, kTypes);
    std::erase_if(nodes, [](const AstNode* definition) {
        return definition->child_for_field_name("body") == nullptr;
    });
    return nodes;
}
const AstNode* function_declarator(const AstNode& function) {
    const auto* current = function.child_for_field_name("declarator");
    while (current && current->type != "function_declarator") {
        const auto* inner = optional_field(current, "declarator");
        current = inner ? inner : first_named(current);
    }
    return current;
}
std::string function_name(const AstNode& function) {
    const auto* name = optional_field(function_declarator(function), "declarator");
    return name ? name->text : "<anonymous>";
}
SyntaxNodes parameters(const AstNode& function) {
    SyntaxNodes result;
    const auto* list = optional_field(function_declarator(function), "parameters");
    if (list)
        for (const auto* param : list->named_children)
            if (has_type(param, {"parameter_declaration", "optional_parameter_declaration"}))
                result.push_back(param);
    return result;
}
const AstNode* declared_identifier(const AstNode* declarator) {
    while (declarator) {
        if (has_type(declarator, {"identifier", "field_identifier"})) return declarator;
        if (const auto* inner = optional_field(declarator, "declarator"))
            declarator = inner;
        else
            return named_identifier(*declarator);
    }
    return nullptr;
}
bool inside_nested_lambda(const AstNode& node, const AstNode& function) noexcept {
    for (const auto* parent = node.parent; parent && parent != &function; parent = parent->parent)
        if (parent->type == "lambda_expression") return true;
    return false;
}
SyntaxNodes identifier_uses(const AstNode& scope, std::string_view name) {
    auto nodes = scope.descendants_of_type("identifier");
    std::erase_if(nodes, [name](const AstNode* identifier) {
        return std::string_view(identifier->text) != name;
    });
    std::stable_sort(nodes.begin(), nodes.end(), [](const auto* lhs, const auto* rhs) {
        return rhs->start_index > lhs->start_index;
    });
    return nodes;
}
SourcePosition position(const AstNode& node) noexcept {
    return {node.start_position.row + 1, node.start_position.column + 1};
}
const AstNode* closest(const AstNode& node, std::span<const std::string_view> types) noexcept {
    for (const auto* current = &node; current; current = current->parent)
        if (std::ranges::find(types, current->type) != types.end()) return current;
    return nullptr;
}
const AstNode* enclosing_function(const AstNode& node) noexcept {
    constexpr std::array<std::string_view, 1> kTypes{"function_definition"};
    return closest(node, kTypes);
}
bool contains(const AstNode& ancestor, const AstNode& node) noexcept {
    return node.start_index >= ancestor.start_index && end_point(node) <= end_point(ancestor);
}
} // namespace anatomia::code_checks
