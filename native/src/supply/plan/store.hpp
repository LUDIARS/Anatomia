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

inline constexpr std::string_view kPlanDirRel = ".anatomia/plan";

// Repository identity and destination for a persisted plan copy.
struct PlanRepository {
    std::string id;
    std::string repo_path;
};

// Paths written and independent failures for the remaining repositories.
struct SavePlanResult {
    struct Failure {
        std::string path;
        std::string reason;
    };
    std::vector<std::string> written;
    std::vector<Failure> failed;
};

// Derive the stable file identifier from the trimmed task and sorted repo names.
[[nodiscard]] SupplyResult<std::string> plan_hash(std::string_view task,
                                                  std::span<const std::string> repos);
// Validate the task hash before constructing a path inside the plan directory.
[[nodiscard]] SupplyResult<std::string> plan_file_path(std::string_view repo_path,
                                                       std::string_view task_hash);
// Invalid hashes fail the operation. Per-repository failures travel alongside successful writes.
[[nodiscard]] SupplyResult<SavePlanResult> save_plan(const Plan& plan,
                                                     std::span<const PlanRepository> repositories);
// Read a saved plan and check its version and structure.
[[nodiscard]] SupplyResult<Plan> load_plan(std::string_view file);
// Find the newest saved plan if any are present.
[[nodiscard]] SupplyResult<std::optional<std::string>> latest_plan_file(std::string_view repo_path);

} // namespace anatomia::supply
