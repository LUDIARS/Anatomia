// Domain: supply-verify
#pragma once

#include "supply/plan/collect.hpp"

#include <lapilli/ordered.hpp>

#include <string>
#include <vector>

namespace anatomia::supply {

// Responsibility and type names used to search for existing implementations.
struct DuplicateQuery {
    std::string responsibility;
    std::vector<std::string> needed_types;
};

// Rank possible duplicates outside the target domain's own files.
[[nodiscard]] std::vector<PlanDuplicate> find_duplicates(
    const PlanRepo& repo, const DuplicateQuery& query,
    const lapilli::OrderedSet<std::string>& own_files);

} // namespace anatomia::supply
