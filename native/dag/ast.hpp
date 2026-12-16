#pragma once

#include "normalize.hpp"
#include <algorithm>
#include <optional>

namespace anatomia::dag::detail {
inline bool named(const AstNode& node, std::string_view type) {
    return node.named && !node.extra && node.type == type;
}

inline bool token(const AstNode& node, std::string_view text) {
    return !node.named && !node.extra && node.children.empty() &&
           node.type == text && node.text == text;
}

inline std::vector<const AstNode*> significant(const AstNode& node) {
    std::vector<const AstNode*> result;
    for (const auto& child : node.children) {
        if (child.type != "comment") result.push_back(&child);
    }
    return result;
}

inline bool keyword(const AstNode& node, std::string_view kind, std::string_view text) {
    return named(node, kind) && node.children.size() == 1 && token(node.children[0], text);
}

inline bool leaf(const AstNode& node, std::string_view kind) {
    return named(node, kind) && node.children.empty() && !node.text.empty() &&
           node.text.find_first_of(" \t\r\n\v\f") == std::string::npos;
}

struct Parameter {
    std::string_view type;
    std::string_view name;
    bool is_const;
};

// Body and signature must assign identical slots to the same parameter list.
inline std::optional<std::vector<Parameter>> bindings(const AstNode& list) {
    if (!named(list, "parameter_list")) return std::nullopt;
    const auto nodes = significant(list);
    if (nodes.size() < 2 || !token(*nodes.front(), "(") || !token(*nodes.back(), ")")) {
        return std::nullopt;
    }
    std::vector<Parameter> params;
    if (nodes.size() > 2 && nodes.size() % 2 == 0) return std::nullopt;
    for (std::size_t i = 1; i < nodes.size() - 1; i += 2) {
        if (i > 1 && !token(*nodes[i - 1], ",")) return std::nullopt;
        if (!named(*nodes[i], "parameter_declaration")) return std::nullopt;
        const auto p = significant(*nodes[i]);
        const bool qualified = p.size() == 3 && keyword(*p.front(), "type_qualifier", "const");
        if (p.size() != 2 && !qualified) return std::nullopt;
        const auto& type = *p[p.size() - 2];
        const auto& id = *p.back();
        if (!leaf(type, "primitive_type") || type.text == "void" || !leaf(id, "identifier") ||
            std::ranges::find(params, id.text, &Parameter::name) != params.end()) {
            return std::nullopt;
        }
        params.push_back({type.text, id.text, qualified});
    }
    return params;
}
}
