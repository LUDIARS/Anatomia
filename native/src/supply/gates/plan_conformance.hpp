// Domain: supply-verify
#pragma once

#include "common/types.hpp"
#include "supply/error.hpp"
#include "supply/plan/conformance.hpp"

#include <span>
#include <string>
#include <string_view>

namespace anatomia::supply {

inline constexpr std::string_view kPlanConformanceGate = "plan_conformance";

// Advisory check over the entire diff, separate from the per-file gate list.
[[nodiscard]] SupplyResult<GateResult> plan_conformance_gate(
    const Plan& plan, std::span<const std::string> changed_paths,
    const PlanConformanceOptions& options = PlanConformanceOptions{});

} // namespace anatomia::supply
