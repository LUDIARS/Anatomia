#include "normalize.hpp"

#include <algorithm>
#include <optional>

namespace anatomia::dag {
namespace {
using Result = std::expected<std::string, NormalizeError>;
using Parameters = std::vector<std::string_view>;
constexpr auto unsupported = std::unexpected(NormalizeError::unsupported);
constexpr unsigned max_expression_depth = 64;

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

Result expression(const AstNode& node, const Parameters& names, unsigned depth) {
    if (depth > max_expression_depth) return std::unexpected(NormalizeError::depth);
    if (node.children.empty() && !node.text.empty()) {
        if (named(node, "identifier")) {
            const auto pos = std::ranges::find(names, node.text);
            if (pos == names.end()) return "(id " + node.text + ")";
            return "(id $p" + std::to_string(pos - names.begin()) + ")";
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
}

Result normalize_body(const FunctionAst& fn) {
    if (fn.language != "cpp" || fn.grammar != cpp_grammar_sha256) {
        return std::unexpected(NormalizeError::grammar);
    }
    if (fn.has_error) return std::unexpected(NormalizeError::syntax);
    if (!fn.body) return std::unexpected(NormalizeError::no_body);
    if (!fn.parameters || !named(*fn.body, "compound_statement")) return unsupported;
    const auto names = bindings(*fn.parameters);
    if (!names) return unsupported;
    const auto body = significant(*fn.body);
    if (body.size() < 2 || body.size() > 3 || !token(*body.front(), "{") ||
        !token(*body.back(), "}")) return unsupported;
    if (body.size() == 2) return "(compound_statement (t {) (t }))";
    if (!named(*body[1], "return_statement")) return unsupported;
    const auto stmt = significant(*body[1]);
    if (stmt.size() < 2 || stmt.size() > 3 || !token(*stmt.front(), "return") ||
        !token(*stmt.back(), ";")) return unsupported;
    std::string result = "(compound_statement (t {) (return_statement (t return)";
    if (stmt.size() == 3) {
        auto value = expression(*stmt[1], *names, 1);
        if (!value) return value;
        result += " " + *value;
    }
    return result + " (t ;)) (t }))";
}
}
