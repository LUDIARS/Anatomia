// Domain: static-anatomy
#pragma once

#include "common/types.hpp"

#include <lapilli/text.hpp>

#include <concepts>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>

namespace anatomia::dag::detail {

// Test a nullable grammar node against a set of type names.
inline bool is(const AstNode* node, std::initializer_list<std::string_view> types) {
    if (node) {
        for (auto type : types) {
            if (node->type == type) return true;
        }
    }
    return false;
}

// Look up a grammar field without requiring its parent to be present.
inline const AstNode* field(const AstNode* node, const std::string& name) {
    return node ? node->child_for_field_name(name) : nullptr;
}

// Select the leading named child, including an extra node when present.
inline const AstNode* first_named(const AstNode* node) {
    return node && !node->named_children.empty() ? node->named_children.front() : nullptr;
}

// Find the first named child of a requested type in source order.
inline const AstNode* named(const AstNode* node, std::initializer_list<std::string_view> types) {
    if (node) {
        for (const auto* child : node->named_children) {
            if (is(child, types)) return child;
        }
    }
    return nullptr;
}

// Distinguish absent nodes from a present, empty source range.
inline std::optional<std::string> text_of(const AstNode* node) {
    if (!node) return std::nullopt;
    return node->text;
}

// Preorder and source order, including recovery nodes.
template <std::invocable<const AstNode&> Visitor>
void walk_named(const AstNode& root, Visitor visit) {
    AstNode::Children stack{&root};
    while (!stack.empty()) {
        const auto* node = stack.back();
        stack.pop_back();
        visit(*node);
        const auto& children = node->named_children;
        for (auto it = children.rbegin(); it != children.rend(); ++it) {
            if (*it) stack.push_back(*it);
        }
    }
}

// ECMAScript WhiteSpace + LineTerminator, including BOM and excluding U+0085.
inline bool js_whitespace(char16_t unit) {
    return (unit >= 9 && unit <= 13) || unit == 0x20 || unit == 0xa0 || unit == 0x1680 ||
           (unit >= 0x2000 && unit <= 0x200a) || unit == 0x2028 || unit == 0x2029 ||
           unit == 0x202f || unit == 0x205f || unit == 0x3000 || unit == 0xfeff;
}

// Normalize whitespace for signatures, or remove it for dependency arrays.
inline std::string collapse(std::string_view text, bool remove_all = false) {
    std::u16string result;
    bool pending = false;
    for (const auto unit : lapilli::text::to_utf16(text)) {
        if (js_whitespace(unit)) {
            pending = !remove_all && !result.empty();
        } else {
            if (pending) result += u' ';
            result += unit;
            pending = false;
        }
    }
    return lapilli::text::to_utf8(result);
}

} // namespace anatomia::dag::detail
