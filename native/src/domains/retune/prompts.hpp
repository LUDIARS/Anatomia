// Domain: domain-modeling
#pragma once

#include "domains/retune/types.hpp"

#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::domains::retune {

// A proposed domain with module hints awaiting directory assignments.
struct DomainSkeleton {
    struct ModuleHint {
        std::string name;
        std::string description;
    };

    std::string name;
    std::string description;
    std::vector<ModuleHint> module_hints;
};

// Evidence for considering a merge within a single domain.
struct SmallModule {
    std::string name;
    std::string domain;
    std::size_t node_count = 0;
    std::string description;
};

// Ask for domains grounded in the project purpose, features and optional screens.
[[nodiscard]] std::string step1_prompt(
    std::string_view project, std::string_view purpose, std::span<const std::string> spec_headings,
    std::span<const DirStat> dirs,
    std::span<const std::string> screens = std::span<const std::string>{});
// Match heavy directories to the proposed domain and module names.
[[nodiscard]] std::string step2_prompt(std::span<const DomainSkeleton> domains,
                                       std::span<const DirStat> dirs);
// Request groups for small or unassigned directories.
[[nodiscard]] std::string step3_prompt(std::span<const DomainSkeleton> domains,
                                       std::span<const DirStat> leftovers);
// Restrict review evidence to the domains relevant to this decision.
[[nodiscard]] std::vector<std::string> review_evidence_section(
    const DomainReviewSummary* review, std::span<const std::string> domain_names);
// Request a partition of an oversized domain without losing modules.
[[nodiscard]] std::string step5_prompt(const DomainPlan& domain,
                                       const DomainReviewSummary* review = nullptr);
// Request merges of small modules within their existing domains.
[[nodiscard]] std::string step6_prompt(std::span<const SmallModule> small_modules,
                                       const DomainReviewSummary* review = nullptr);

} // namespace anatomia::domains::retune
