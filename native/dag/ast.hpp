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

enum class Layer { pointer, const_pointer, lvalue, rvalue };

struct Declarator {
    const AstNode* terminal;
    std::vector<Layer> layers;
};

// Tree-sitter wraps the identifier (or function_declarator) from outside in.
// Accept up to two layers, with a reference only as the final layer.
inline std::optional<Declarator> unwrap(const AstNode& root) {
    Declarator result{&root, {}};
    constexpr std::size_t max_layers = 2;
    while (named(*result.terminal, "pointer_declarator") ||
           named(*result.terminal, "reference_declarator")) {
        if (result.layers.size() == max_layers) return std::nullopt;
        const auto parts = significant(*result.terminal);
        if (named(*result.terminal, "reference_declarator")) {
            if (parts.size() != 2) return std::nullopt;
            if (token(*parts[0], "&")) result.layers.push_back(Layer::lvalue);
            else if (token(*parts[0], "&&")) result.layers.push_back(Layer::rvalue);
            else return std::nullopt;
            result.terminal = parts.back();
            break;
        }
        if (parts.size() < 2 || parts.size() > 3 || !token(*parts[0], "*")) return std::nullopt;
        if (parts.size() == 3 && !keyword(*parts[1], "type_qualifier", "const")) return std::nullopt;
        result.layers.push_back(parts.size() == 3 ? Layer::const_pointer : Layer::pointer);
        result.terminal = parts.back();
    }
    return result;
}

struct Parameter {
    std::string_view type;
    std::string_view name;
    bool is_const;
    std::vector<Layer> layers;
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
        const auto decl = unwrap(*p.back());
        if (!decl) return std::nullopt;
        const auto& id = *decl->terminal;
        if (!leaf(type, "primitive_type") || type.text == "void" || !leaf(id, "identifier") ||
            std::ranges::find(params, id.text, &Parameter::name) != params.end()) {
            return std::nullopt;
        }
        params.push_back({type.text, id.text, qualified, decl->layers});
    }
    return params;
}
}
