// Domain: supply-verify
#pragma once

#include "supply/plan/types.hpp"

#include <optional>
#include <span>
#include <string>
#include <vector>

namespace anatomia::domains {
struct ProgramDomainConfig;
} // namespace anatomia::domains

namespace anatomia::supply {

// Policy violations and dependencies with insufficient layer information.
struct PlanLayerAnalysis {
    std::vector<PlanLayerWarning> warnings;
    std::vector<PlanUnresolved> unresolved;
};

// Resolve the layer of a planned item under the specified configuration.
[[nodiscard]] std::optional<std::string> item_layer(const domains::ProgramDomainConfig& config,
                                                    const PlanItem& item);
// Check dependencies between items against the layer policy.
[[nodiscard]] PlanLayerAnalysis build_plan_layer_warnings(
    std::span<const PlanItem> items, const domains::ProgramDomainConfig& config);

} // namespace anatomia::supply
