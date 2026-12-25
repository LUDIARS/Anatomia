// @spec C++ code-level static checks
#pragma once
#include "code_checks/syntax.hpp"

#include <algorithm>
#include <initializer_list>
#include <utility>

namespace anatomia::code_checks::query {
// Nullable child queries borrow the caller's live DAG tree.
inline const AstNode* optional_field(const AstNode* node, const std::string& name) {
    return node ? node->child_for_field_name(name) : nullptr;
}
// Match a short list of grammar symbols without constructing an owning set.
inline bool has_type(const AstNode* node, std::initializer_list<std::string_view> types) {
    return node && std::ranges::find(types, node->type) != types.end();
}
// Missing text cannot match a nonempty token.
inline std::string_view node_text(const AstNode* node) {
    return node ? std::string_view(node->text) : std::string_view{};
}
// Pick the first named child, including extra nodes, like web-tree-sitter.
inline const AstNode* first_named(const AstNode* node) {
    return node && !node->named_children.empty() ? node->named_children.front() : nullptr;
}
// Find a directly nested identifier in a wrapped declaration.
inline const AstNode* named_identifier(const AstNode& node) {
    for (const auto* child : node.named_children)
        if (child->type == "identifier") return child;
    return nullptr;
}
// End positions order exactly like UTF-16 offsets within the same file.
inline auto end_point(const AstNode& node) {
    return std::pair{node.end_position.row, node.end_position.column};
}
// Compare half-open ranges, including adjacent statements.
inline bool ends_before(const AstNode& left, const AstNode& right) {
    return end_point(left) <= std::pair{right.start_position.row, right.start_position.column};
}
// Recognize loop boundaries shared by scope and nesting rules.
inline bool is_loop(const AstNode* node) {
    return has_type(node, {"for_statement", "for_range_loop", "while_statement", "do_statement"});
}
} // namespace anatomia::code_checks::query
