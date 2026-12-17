#pragma once

#include <expected>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::dag {
// Projection of a parser-owned tree. Preserve child order and UTF-8 leaf text,
// including the complete string_literal. Positions are deliberately absent.
struct AstNode {
    std::string type;
    bool named{};
    bool extra{};
    std::string text;
    std::vector<AstNode> children;
};

inline constexpr std::string_view cpp_grammar_sha256 =
    "f6afdf53bfd6de76557bb7edb624a3a3869e14d9a83b78433f93617ecee42527";

// SHA-256 of the locked native parser.c, scanner.c, tree_sitter/parser.h, in order.
inline constexpr std::string_view cpp_native_sha256 =
    "6985afb9c94ff7531bcc7d3b5797f8d674f4bd0875afbd896ab85d6c3b034457";

inline bool known_cpp_grammar(std::string_view hash) {
    return hash == cpp_grammar_sha256 || hash == cpp_native_sha256;
}

struct FunctionAst {
    std::string_view language;
    std::string_view grammar;
    bool has_error; // translation_unit.hasError, including missing tokens
    const AstNode* parameters;
    const AstNode* body;
};

enum class NormalizeError { grammar, syntax, no_body, unsupported, depth };

[[nodiscard]] std::expected<std::string, NormalizeError> normalize_body(const FunctionAst& fn, std::vector<std::string>* direct_calls = nullptr);
}
