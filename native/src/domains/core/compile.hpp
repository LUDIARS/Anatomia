// Domain: domain-modeling
#pragma once

#include "common/expected.hpp"
#include "common/types.hpp"
#include "domains/core/error.hpp"
#include "domains/core/ontology.hpp"

#include <vector>

namespace anatomia::domains {

// Emit preset rules for supply and verify, warning on each malformed regex parameter.
[[nodiscard]] Expected<std::vector<Rule>, DomainDiagnostic> compile_domain_rules(
    const DomainOntology& ontology);

} // namespace anatomia::domains
