// Domain: supply-verify
#pragma once

#include "supply/error.hpp"
#include "supply/plan/collect.hpp"

#include <lapilli/ordered.hpp>

#include <string>
#include <string_view>
#include <vector>

namespace anatomia::supply {

// candidate is borrowed from the caller for this call and may be absent for a new domain.
[[nodiscard]] lapilli::OrderedSet<std::string> domain_files(const PlanRepo& repo,
                                                            std::string_view domain,
                                                            const PlanDomainCandidate* candidate);
// Collect types and public API functions belonging to the target domain.
[[nodiscard]] SupplyResult<std::vector<PlanDataDef>> collect_data_defs(
    const PlanRepo& repo, std::string_view domain, const PlanDomainCandidate* candidate);

} // namespace anatomia::supply
