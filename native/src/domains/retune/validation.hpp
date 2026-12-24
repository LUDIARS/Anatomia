// Domain: domain-modeling
#pragma once

#include "domains/retune/error.hpp"
#include "domains/retune/types.hpp"

#include <variant>

namespace anatomia::domains::retune {

// Check that every domain name can be used as an ontology identity.
[[nodiscard]] Expected<std::monostate, RetuneDiagnostic> assert_taxonomy_domain_names(
    const Taxonomy& taxonomy);

} // namespace anatomia::domains::retune
