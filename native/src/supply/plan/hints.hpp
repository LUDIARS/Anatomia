// Domain: supply-verify
#pragma once

#include "supply/error.hpp"

#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::map {
struct DomainMapHit;
struct MapProjectSource;
struct LoadBundleOptions;
} // namespace anatomia::map

namespace anatomia::supply {

// A project and domain suggested by map search.
struct PlanMapTarget {
    std::string project;
    std::string domain;
};

// Candidate targets, original search evidence and outstanding questions.
struct PlanMapHints {
    std::vector<std::string> projects;
    std::vector<std::string> domain_hints;
    std::vector<PlanMapTarget> targets;
    // Keep the full ranked hits from the map layer, including their evidence.
    std::shared_ptr<const std::vector<map::DomainMapHit>> hits;
    std::vector<std::string> questions;
    std::vector<std::string> notes;
};

// Optional bundle configuration, result limit and project scope.
struct CollectMapHintsOptions {
    // Borrowed from the caller until collect_map_hints returns.
    const map::LoadBundleOptions* bundle = nullptr;
    std::optional<double> limit;
    std::optional<std::vector<std::string>> projects;
};

// Search the selected project sources for planning guidance.
[[nodiscard]] SupplyResult<PlanMapHints> collect_map_hints(
    std::string_view task, std::span<const map::MapProjectSource> sources,
    const CollectMapHintsOptions& options = CollectMapHintsOptions{});
// Project previously ranked map results into plan hints without another search.
[[nodiscard]] PlanMapHints from_hits(std::string_view task, std::span<const map::DomainMapHit> hits,
                                     std::vector<std::string> notes = std::vector<std::string>{});

} // namespace anatomia::supply
