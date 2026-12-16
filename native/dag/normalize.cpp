#include "normalize.hpp"

#include <algorithm>
#include <optional>
#include <map>

namespace anatomia::dag {
namespace {
using Result = std::expected<std::string, NormalizeError>;
using Parameters = std::vector<std::string_view>;
constexpr auto unsupported = std::unexpected(NormalizeError::unsupported);
constexpr unsigned max_expression_depth = 64;
constexpr unsigned max_block_depth = 64;
using Names = std::map<std::string_view, std::string>;
using Status = std::expected<void, NormalizeError>;

bool named(const AstNode& node, std::string_view type) {
    return node.named && !node.extra && node.type == type;
}

bool token(const AstNode& node, std::string_view text) {
    return !node.named && !node.extra && node.children.empty() &&
           node.type == text && node.text == text;
}

std::vector<const AstNode*> significant(const AstNode& node) {
    std::vector<const AstNode*> result;
    for (const auto& child : node.children) {
        if (child.type != "comment") result.push_back(&child);
    }
    return result;
}

std::optional<Parameters> bindings(const AstNode& list) {
    if (!named(list, "parameter_list")) return std::nullopt;
    const auto nodes = significant(list);
    if (nodes.size() < 2 || !token(*nodes.front(), "(") || !token(*nodes.back(), ")")) {
        return std::nullopt;
    }
    Parameters names;
    if (nodes.size() > 2 && nodes.size() % 2 == 0) return std::nullopt;
    for (std::size_t i = 1; i < nodes.size() - 1; i += 2) {
        if (i > 1 && !token(*nodes[i - 1], ",")) return std::nullopt;
        if (!named(*nodes[i], "parameter_declaration")) return std::nullopt;
        const auto p = significant(*nodes[i]);
        if (p.size() != 2 || !named(*p[0], "primitive_type") || !named(*p[1], "identifier") ||
            p[0]->text.empty() || p[1]->text.empty() || !p[0]->children.empty() ||
            !p[1]->children.empty() || std::ranges::find(names, p[1]->text) != names.end()) {
            return std::nullopt;
        }
        names.push_back(p[1]->text);
    }
    return names;
}

// Match collectLocalNames: first spelling wins across the whole function.
// Inspect only direct declarators, never identifiers inside initializers.
Status collect_declaration(const AstNode& node, Names& names) {
    const auto items = significant(node);
    if (items.size() < 3 || items.size() % 2 == 0 ||
        !named(*items.front(), "primitive_type") || items.front()->text.empty() ||
        !items.front()->children.empty() || !token(*items.back(), ";")) return unsupported;
    for (std::size_t i = 1; i < items.size() - 1; i += 2) {
        if (i > 1 && !token(*items[i - 1], ",")) return unsupported;
        const AstNode* id = items[i];
        if (named(*id, "init_declarator")) {
            const auto init = significant(*id);
            if (init.size() != 3 || !token(*init[1], "=")) return unsupported;
            id = init.front();
        }
        if (!named(*id, "identifier") || !id->children.empty() || id->text.empty()) {
            return unsupported;
        }
        names.try_emplace(id->text, "$v" + std::to_string(names.size()));
    }
    return {};
}

Status collect_block(const AstNode& node, Names& names, unsigned depth) {
    if (depth > max_block_depth) return std::unexpected(NormalizeError::depth);
    const auto items = significant(node);
    if (items.size() < 2 || !token(*items.front(), "{") || !token(*items.back(), "}")) {
        return unsupported;
    }
    for (std::size_t i = 1; i < items.size() - 1; ++i) {
        const auto& child = *items[i];
        if (named(child, "return_statement")) continue;
        if (named(child, "declaration")) {
            if (auto ok = collect_declaration(child, names); !ok) return ok;
        } else if (named(child, "compound_statement")) {
            if (auto ok = collect_block(child, names, depth + 1); !ok) return ok;
        } else {
            return unsupported;
        }
    }
    return {};
}

Result expression(const AstNode& node, const Names& names, unsigned depth) {
    if (depth > max_expression_depth) return std::unexpected(NormalizeError::depth);
    if (node.children.empty() && !node.text.empty()) {
        if (named(node, "identifier")) {
            const auto pos = names.find(node.text);
            if (pos == names.end()) return "(id " + node.text + ")";
            return "(id " + pos->second + ")";
        }
        if (named(node, "number_literal") || named(node, "string_literal")) {
            return "(lit " + node.text + ")";
        }
    }
    if (!named(node, "binary_expression")) return unsupported;
    const auto parts = significant(node);
    if (parts.size() != 3 || !(token(*parts[1], "+") || token(*parts[1], "-"))) {
        return unsupported;
    }
    const auto left = expression(*parts[0], names, depth + 1);
    if (!left) return left;
    const auto right = expression(*parts[2], names, depth + 1);
    if (!right) return right;
    return "(binary_expression " + *left + " (t " + parts[1]->text + ") " + *right + ")";
}

// collect_block has validated the block depth, delimiters and binding shapes.
Result emit_declaration(const AstNode& node, const Names& names) {
    const auto items = significant(node);
    std::string result = "(declaration (sym " + items.front()->text + ")";
    for (std::size_t i = 1; i < items.size() - 1; i += 2) {
        if (i > 1) result += " (t ,)";
        if (named(*items[i], "identifier")) {
            result += " (id " + names.at(items[i]->text) + ")";
            continue;
        }
        const auto init = significant(*items[i]);
        const auto value = expression(*init[2], names, 1);
        if (!value) return value;
        result += " (init_declarator (id " + names.at(init[0]->text) + ") (t =) " + *value + ")";
    }
    return result + " (t ;))";
}

Result emit_return(const AstNode& node, const Names& names) {
    const auto stmt = significant(node);
    if (stmt.size() < 2 || stmt.size() > 3 || !token(*stmt.front(), "return") ||
        !token(*stmt.back(), ";")) return unsupported;
    std::string result = "(return_statement (t return)";
    if (stmt.size() == 3) {
        auto value = expression(*stmt[1], names, 1);
        if (!value) return value;
        result += " " + *value;
    }
    return result + " (t ;))";
}

Result emit_block(const AstNode& node, const Names& names) {
    const auto items = significant(node);
    std::string result = "(compound_statement (t {)";
    for (std::size_t i = 1; i < items.size() - 1; ++i) {
        const auto& child = *items[i];
        Result part = unsupported;
        if (named(child, "compound_statement")) part = emit_block(child, names);
        else if (named(child, "declaration")) part = emit_declaration(child, names);
        else if (named(child, "return_statement")) part = emit_return(child, names);
        if (!part) return part;
        result += " " + *part;
    }
    return result + " (t }))";
}
}

Result normalize_body(const FunctionAst& fn) {
    if (fn.language != "cpp" || fn.grammar != cpp_grammar_sha256) {
        return std::unexpected(NormalizeError::grammar);
    }
    if (fn.has_error) return std::unexpected(NormalizeError::syntax);
    if (!fn.body) return std::unexpected(NormalizeError::no_body);
    if (!fn.parameters || !named(*fn.body, "compound_statement")) return unsupported;
    const auto params = bindings(*fn.parameters);
    if (!params) return unsupported;
    Names names;
    if (auto ok = collect_block(*fn.body, names, 1); !ok) return std::unexpected(ok.error());
    // Node resolves locals before parameters even outside a shadowing block.
    for (std::size_t i = 0; i < params->size(); ++i) {
        names.try_emplace((*params)[i], "$p" + std::to_string(i));
    }
    return emit_block(*fn.body, names);
}
}
