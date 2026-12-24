// Domain: supply-verify
#pragma once

#include "supply/error.hpp"
#include "supply/plan/types.hpp"

#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::supply {

// Matched paths, unexpected changes and undeclared domains found during review.
struct PlanConformance {
    bool pass = false;
    std::vector<std::string> off_plan;
    std::vector<std::string> undeclared_new_domains;
    std::vector<std::string> on_plan;
};

// Optional restriction to a single repository in a multi-repository plan.
struct PlanConformanceOptions {
    std::optional<std::string> repo;
};

// Reconcile observed paths with the planned work and ownership rules.
[[nodiscard]] SupplyResult<PlanConformance> evaluate_plan_conformance(
    const Plan& plan, std::span<const std::string> changed_paths,
    const PlanConformanceOptions& options = PlanConformanceOptions{});
// Check a changed path against one planned location.
[[nodiscard]] bool matches_planned_path(std::string_view planned, std::string_view path);

} // namespace anatomia::supply
