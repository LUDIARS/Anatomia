#pragma once

#include "normalize.hpp"
#include <span>

namespace anatomia::dag {
struct Ancestor {
    std::string kind;
    std::string name_kind;
    std::string name;
};

// The parent kind is taken from the original parser tree, before projection.
// A missing parent cannot establish that the function has an empty scope.
struct DefinitionAst {
    std::string_view language;
    std::string_view grammar;
    bool has_error;
    std::string_view parent_kind;
    const AstNode* definition;
    // From the parent's parent through translation_unit, inclusive.
    std::span<const Ancestor> ancestors{};
};

struct NormalizedFunction {
    std::string signature;
    std::string body;
    std::string name;
    std::string qualified_name;
};

// Return neither component unless both are supported for this same definition.
[[nodiscard]] std::expected<NormalizedFunction, NormalizeError>
normalize_function(const DefinitionAst& input, std::vector<std::string>* direct_calls = nullptr);
}
