#pragma once

#include "supply/plan/collect.hpp"

#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::supply {

// Proposed work before data definitions, duplicates and exemplars are attached.
struct DecomposedItem {
    std::string repo;
    std::string domain;
    std::optional<std::vector<std::string>> depends_on;
    std::optional<std::string> source_id;
    PlanStatus status = PlanStatus::Existing;
    std::string responsibility;
    std::vector<std::string> planned_paths;
    std::vector<std::string> needed_types;
    std::optional<PlanNewDomain> new_domain;
};

// Proposed work together with unresolved assignments and open questions.
struct Decomposition {
    std::vector<DecomposedItem> items;
    std::vector<PlanUnresolved> unresolved;
    std::vector<std::string> questions;
};

// What a ranked list of domains cannot say. An invented order would invent the very fact that the
// layer warnings are about.
inline constexpr std::string_view kDependencyLimitNote =
    "決定的検出は item 間の依存方向を確定できないため dependsOn は空です "
    "(層間依存の事前警告は出ません)。";
// Assign work from repository evidence when model decomposition is unavailable.
[[nodiscard]] Decomposition decompose_deterministically(
    std::string_view task, std::span<const PlanRepo> repos,
    std::span<const PlanDomainCandidate> candidates);

} // namespace anatomia::supply
