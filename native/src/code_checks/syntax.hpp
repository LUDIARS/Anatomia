// Domain: code-checks
#pragma once

#include "common/types.hpp"

#include <span>
#include <string>
#include <string_view>

namespace anatomia::code_checks {

// All returned nodes borrow storage from the caller's syntax tree.
using SyntaxNodes = AstNode::Children;

// Visit the root and every descendant in pre-order, including unnamed tokens.
[[nodiscard]] SyntaxNodes walk(const AstNode& root);

// Filter the traversal by node type, preserving order.
[[nodiscard]] SyntaxNodes nodes_of_type(const AstNode& root,
                                        std::span<const std::string_view> types);

// Find function definitions with bodies.
[[nodiscard]] SyntaxNodes function_definitions(const AstNode& root);

// Follow wrapped pointer or reference declarators to the function declarator.
[[nodiscard]] const AstNode* function_declarator(const AstNode& function [[clang::lifetimebound]]);

// Return the qualified spelling or the anonymous-function label.
[[nodiscard]] std::string function_name(const AstNode& function);

// Return ordinary and optional parameter declarations.
[[nodiscard]] SyntaxNodes parameters(const AstNode& function);

// Unwrap a nullable declarator and return its identifier when present.
[[nodiscard]] const AstNode* declared_identifier(const AstNode* declarator
                                                 [[clang::lifetimebound]]);

// Test whether the path to the containing function crosses a nested lambda.
[[nodiscard]] bool inside_nested_lambda(const AstNode& node, const AstNode& function) noexcept;

// Return identifier uses in source order.
[[nodiscard]] SyntaxNodes identifier_uses(const AstNode& scope, std::string_view name);

// Convert the start point to one-based line and column.
[[nodiscard]] SourcePosition position(const AstNode& node) noexcept;

// Look for the nearest selected type, starting with the given node.
[[nodiscard]] const AstNode* closest(const AstNode& node [[clang::lifetimebound]],
                                     std::span<const std::string_view> types) noexcept;

// Find the containing function, including the node itself.
[[nodiscard]] const AstNode* enclosing_function(const AstNode& node
                                                [[clang::lifetimebound]]) noexcept;

// Compare inclusive source ranges in UTF-16 code units.
[[nodiscard]] bool contains(const AstNode& ancestor, const AstNode& node) noexcept;

} // namespace anatomia::code_checks
