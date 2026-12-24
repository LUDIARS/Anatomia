// Domain: supply-verify
#pragma once

#include "supply/error.hpp"
#include "supply/plan/types.hpp"

#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::core {
struct AnalysisContext;
} // namespace anatomia::core

namespace anatomia::supply {

// Repository identity, retained analysis and optional metadata locations.
struct PlanRepo {
    std::string id;
    std::string repo_path;
    // Also retain analyses created by the unregistered --repo path.
    std::shared_ptr<const core::AnalysisContext> ctx;
    std::optional<std::string> ontology_dir;
    std::optional<std::string> knowledge_write_root;
};

// Express a source path relative to the plan's repository root.
[[nodiscard]] std::string repo_relative(std::string_view repo_path, std::string_view file_path);
// Collect the repository's domains as possible planning targets.
[[nodiscard]] SupplyResult<std::vector<PlanDomainCandidate>> collect_candidates(
    const PlanRepo& repo);
// Combine planning candidates while retaining each repository identity.
[[nodiscard]] SupplyResult<std::vector<PlanDomainCandidate>> collect_all_candidates(
    std::span<const PlanRepo> repos);

} // namespace anatomia::supply
