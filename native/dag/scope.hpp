#pragma once

#include "signature.hpp"
#include <optional>

namespace anatomia::dag::detail {
// Missing context must not silently turn a scoped function into a global.
inline std::optional<std::string> enclosing_scope(const DefinitionAst& input) {
    const auto path = input.ancestors;
    std::string_view list = input.parent_kind;
    std::vector<std::string_view> names;
    bool in_namespace = false;
    std::size_t i = 0;
    while (i < path.size()) {
        const auto& owner = path[i++];
        if (owner.name.empty() || owner.name.find_first_of(" :\t\n\r\v\f") != std::string::npos) {
            return std::nullopt;
        }
        if (list == "declaration_list") {
            if (owner.kind != "namespace_definition" || owner.name_kind != "namespace_identifier") {
                return std::nullopt;
            }
            in_namespace = true;
        } else if (list == "field_declaration_list" && !in_namespace) {
            if ((owner.kind != "struct_specifier" && owner.kind != "class_specifier") ||
                owner.name_kind != "type_identifier") return std::nullopt;
        } else {
            return std::nullopt;
        }
        names.push_back(owner.name);
        // A nested class occupies a field_declaration in its enclosing class.
        if (!in_namespace && i < path.size() && path[i].kind == "field_declaration") {
            if (!path[i].name.empty() || !path[i].name_kind.empty()) return std::nullopt;
            ++i;
            if (i == path.size() || path[i].kind != "field_declaration_list") return std::nullopt;
        } else if (i < path.size() && path[i].kind == "field_declaration_list") {
            return std::nullopt;
        }
        if (i == path.size() || !path[i].name.empty() || !path[i].name_kind.empty()) {
            return std::nullopt;
        }
        list = path[i++].kind;
    }
    if (list != "translation_unit") return std::nullopt;
    std::string scope;
    for (auto it = names.rbegin(); it != names.rend(); ++it) {
        if (!scope.empty()) scope += "::";
        scope += *it;
    }
    return scope;
}
}
