#include "signature.hpp"
#include "ast.hpp"
#include "scope.hpp"

#include <utility>

namespace anatomia::dag {
namespace {
using namespace detail;
constexpr auto unsupported = std::unexpected(NormalizeError::unsupported);

std::string wrap(const std::vector<Layer>& layers, std::string inner) {
    for (auto it = layers.rbegin(); it != layers.rend(); ++it) {
        switch (*it) {
        case Layer::pointer: inner = "(pointer_declarator (t *) " + inner + ")"; break;
        case Layer::const_pointer:
            inner = "(pointer_declarator (t *) (type_qualifier (t const)) " + inner + ")";
            break;
        case Layer::lvalue: inner = "(reference_declarator (t &) " + inner + ")"; break;
        case Layer::rvalue: inner = "(reference_declarator (t &&) " + inner + ")"; break;
        }
    }
    return inner;
}

std::string parameter_list(const std::vector<Parameter>& params) {
    std::string out = "(parameter_list (t ()";
    for (std::size_t i = 0; i < params.size(); ++i) {
        if (i != 0) out += " (t ,)";
        out += " (parameter_declaration";
        if (params[i].is_const) out += " (type_qualifier (t const))";
        out += " (primitive_type ";
        out += params[i].type;
        out += ") " + wrap(params[i].layers, "(param-name $p" + std::to_string(i) + ")") + ")";
    }
    return out + " (t )))";
}

std::expected<std::string, NormalizeError>
normalize_signature(const std::vector<const AstNode*>& parts,
                    const std::vector<const AstNode*>& declarator,
                    const std::vector<Layer>& layers, const std::string& scope, bool method) {
    std::string out = "(sig (scope " + scope + ") (function_definition";
    bool has_const = false;
    bool has_static = false;
    bool has_inline = false;
    for (std::size_t i = 0; i < parts.size() - 3; ++i) {
        const auto& modifier = *parts[i];
        if (!has_const && keyword(modifier, "type_qualifier", "const")) {
            has_const = true;
            out += " (type_qualifier (t const))";
        } else if (!has_static && keyword(modifier, "storage_class_specifier", "static")) {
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
    std::string result_type;
    if (leaf(type, "primitive_type")) {
        result_type = "(primitive_type " + type.text + ")";
    } else if (named(type, "placeholder_type_specifier") && type.children.size() == 1 &&
               leaf(type.children.front(), "auto") && type.children.front().text == "auto" &&
               layers.empty() && !has_const) {
        result_type = "(placeholder_type_specifier (auto auto))";
    } else {
        return unsupported;
    }
    if (!leaf(*declarator[0], method ? "field_identifier" : "identifier")) {
        return unsupported;
    }
    const auto params = bindings(*declarator[1]);
    if (!params) return unsupported;
    std::string fn = "(function_declarator (" + declarator[0]->type + " " +
                     declarator[0]->text + ") " + parameter_list(*params);
    std::size_t index = 2;
    if (method && !has_static) {
        if (index < declarator.size() && keyword(*declarator[index], "type_qualifier", "const")) {
            fn += " (type_qualifier (t const))";
            ++index;
        }
        if (index < declarator.size() && keyword(*declarator[index], "ref_qualifier", "&")) {
            fn += " (ref_qualifier (t &))";
            ++index;
        } else if (index < declarator.size() && keyword(*declarator[index], "ref_qualifier", "&&")) {
            fn += " (ref_qualifier (t &&))";
            ++index;
        }
    }
    if (index < declarator.size() && keyword(*declarator[index], "noexcept", "noexcept")) {
        fn += " (noexcept (t noexcept))";
        ++index;
    }
    if (index != declarator.size()) return unsupported;
    return out + " " + result_type + " " + wrap(layers, fn + ")") + "))";
}
}

std::expected<NormalizedFunction, NormalizeError> normalize_function(const DefinitionAst& input) {
    if (input.language != "cpp" || !known_cpp_grammar(input.grammar)) {
        return std::unexpected(NormalizeError::grammar);
    }
    if (input.has_error) return std::unexpected(NormalizeError::syntax);
    if (!input.definition) return std::unexpected(NormalizeError::no_body);
    const auto scope = enclosing_scope(input);
    if (!scope || !named(*input.definition, "function_definition")) return unsupported;
    const auto parts = significant(*input.definition);
    if (parts.size() < 3 || parts.size() > 6 || !named(*parts.back(), "compound_statement")) {
        return unsupported;
    }
    const auto result = unwrap(*parts[parts.size() - 2]);
    if (!result || !named(*result->terminal, "function_declarator")) return unsupported;
    const auto decl = significant(*result->terminal);
    if (decl.size() < 2 || decl.size() > 5) return unsupported;
    auto signature = normalize_signature(parts, decl, result->layers, *scope,
                                         input.parent_kind == "field_declaration_list");
    if (!signature) return std::unexpected(signature.error());
    auto body = normalize_body({input.language, input.grammar, input.has_error, decl[1], parts.back()});
    if (!body) return std::unexpected(body.error());
    return NormalizedFunction{std::move(*signature), std::move(*body)};
}
}
