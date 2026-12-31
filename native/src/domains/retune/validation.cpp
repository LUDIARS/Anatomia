#include "domains/retune/validation.hpp"

#include "domains/core/assignment.hpp"

namespace anatomia::domains::retune {

Expected<std::monostate, RetuneDiagnostic> assert_taxonomy_domain_names(const Taxonomy& taxonomy) {
    for (const auto& domain : taxonomy.domains) {
        if (auto valid = assert_domain_definition_name(domain.name); !valid) {
            return Unexpected(
                RetuneDiagnostic{RetuneError::InvalidTaxonomy, valid.error().message});
        }
    }
    return std::monostate{};
}

} // namespace anatomia::domains::retune
