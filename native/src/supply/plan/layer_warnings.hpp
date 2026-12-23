#pragma once

#include "supply/plan/types.hpp"

#include <optional>
#include <span>
#include <string>
#include <vector>

namespace anatomia::domains::program {
struct ProgramDomainConfig;
} // namespace anatomia::domains::program

namespace anatomia::supply::plan {

// Policy violations and dependencies with insufficient layer information.
struct PlanLayerAnalysis {
    std::vector<PlanLayerWarning> warnings;
    std::vector<PlanUnresolved> unresolved;
};

// Resolve the layer of a planned item under the specified configuration.
[[nodiscard]] std::optional<std::string> item_layer(
    const domains::program::ProgramDomainConfig& config, const PlanItem& item);
// Check dependencies between items against the layer policy.
[[nodiscard]] PlanLayerAnalysis build_plan_layer_warnings(
    std::span<const PlanItem> items, const domains::program::ProgramDomainConfig& config);

} // namespace anatomia::supply::plan
