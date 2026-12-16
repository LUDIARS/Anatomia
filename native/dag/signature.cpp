#include "signature.hpp"
#include "ast.hpp"

#include <utility>

namespace anatomia::dag {
namespace {
using namespace detail;
constexpr auto unsupported = std::unexpected(NormalizeError::unsupported);

std::string parameter_list(const std::vector<Parameter>& params) {
    std::string out = "(parameter_list (t ()";
    for (std::size_t i = 0; i < params.size(); ++i) {
        if (i != 0) out += " (t ,)";
        out += " (parameter_declaration";
        if (params[i].is_const) out += " (type_qualifier (t const))";
        out += " (primitive_type ";
        out += params[i].type;
        out += ") (param-name $p" + std::to_string(i) + "))";
    }
    return out + " (t )))";
}

std::expected<std::string, NormalizeError>
normalize_signature(const std::vector<const AstNode*>& parts,
                    const std::vector<const AstNode*>& declarator) {
    std::string out = "(sig (scope ) (function_definition";
    bool has_static = false;
    bool has_inline = false;
    for (std::size_t i = 0; i < parts.size() - 3; ++i) {
        const auto& modifier = *parts[i];
        if (!has_static && keyword(modifier, "storage_class_specifier", "static")) {
            has_static = true;
            out += " (storage_class_specifier (t static))";
        } else if (!has_inline && keyword(modifier, "storage_class_specifier", "inline")) {
            has_inline = true;
            out += " (storage_class_specifier (t inline))";
        } else {
            return unsupported;
        }
    }
    const auto& type = *parts[parts.size() - 3];
    if (!leaf(type, "primitive_type") || !leaf(*declarator[0], "identifier")) return unsupported;
    const auto params = bindings(*declarator[1]);
    if (!params) return unsupported;
    out += " (primitive_type " + type.text + ") (function_declarator (identifier " +
           declarator[0]->text + ") " + parameter_list(*params);
    if (declarator.size() == 3) {
        if (!keyword(*declarator[2], "noexcept", "noexcept")) return unsupported;
        out += " (noexcept (t noexcept))";
    }
    return out + ")))";
}
}

std::expected<NormalizedFunction, NormalizeError> normalize_function(const DefinitionAst& input) {
    if (input.language != "cpp" || input.grammar != cpp_grammar_sha256) {
        return std::unexpected(NormalizeError::grammar);
    }
    if (input.has_error) return std::unexpected(NormalizeError::syntax);
    if (!input.definition) return std::unexpected(NormalizeError::no_body);
    if (input.parent_kind != "translation_unit" ||
        !named(*input.definition, "function_definition")) return unsupported;
    const auto parts = significant(*input.definition);
    if (parts.size() < 3 || parts.size() > 5 || !named(*parts.back(), "compound_statement") ||
        !named(*parts[parts.size() - 2], "function_declarator")) return unsupported;
    const auto decl = significant(*parts[parts.size() - 2]);
    if (decl.size() < 2 || decl.size() > 3) return unsupported;
    auto signature = normalize_signature(parts, decl);
    if (!signature) return std::unexpected(signature.error());
    auto body = normalize_body({input.language, input.grammar, input.has_error, decl[1], parts.back()});
    if (!body) return std::unexpected(body.error());
    return NormalizedFunction{std::move(*signature), std::move(*body)};
}
}
