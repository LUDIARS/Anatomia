// Domain: supply-verify
#pragma once

#include "supply/error.hpp"
#include "supply/plan/collect.hpp"
#include "supply/plan/decompose_llm.hpp"
#include "supply/plan/hints.hpp"

#include <lapilli/ordered.hpp>

#include <chrono>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::supply {

// Optional decomposition client, clock, map hints and UX-critical assignments.
struct BuildPlanOptions {
    std::optional<bool> no_llm;
    std::optional<LlmDecomposeOptions> llm;
    std::function<std::chrono::system_clock::time_point()> now;
    std::optional<PlanMapHints> map_hints;
    std::optional<lapilli::OrderedMap<std::string, std::vector<std::string>>> ux_critical_domains;
};

// Decompose the task and enrich the items with evidence from the selected repositories.
[[nodiscard]] SupplyResult<Plan> build_plan(std::string_view task, std::span<const PlanRepo> repos,
                                            const BuildPlanOptions& options = BuildPlanOptions{});

} // namespace anatomia::supply
