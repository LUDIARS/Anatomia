#pragma once

#include "normalize.hpp"

namespace anatomia::dag {
// The parent kind is taken from the original parser tree, before projection.
// A missing parent cannot establish that the function has an empty scope.
struct DefinitionAst {
    std::string_view language;
    std::string_view grammar;
    bool has_error;
    std::string_view parent_kind;
    const AstNode* definition;
};

struct NormalizedFunction {
    std::string signature;
    std::string body;
};

// Return neither component unless both are supported for this same definition.
[[nodiscard]] std::expected<NormalizedFunction, NormalizeError>
normalize_function(const DefinitionAst& input);
}
