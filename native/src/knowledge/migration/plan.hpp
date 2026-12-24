// Domain: domain-modeling
#pragma once

#include "knowledge/error.hpp"
#include "knowledge/migration/types.hpp"
#include "knowledge/scene/types.hpp"

#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace anatomia::project {
struct Project;
} // namespace anatomia::project

namespace anatomia::knowledge {

// Borrow the caller's project, log state and manifest information through planning.
struct LegacyMigrationPlanView {
    const project::Project& project;
    const KnowledgeGraph& state;
    const std::optional<SceneManifest>& scene_manifest;
    std::span<const std::string> scene_manifest_stale_reasons;
    std::string_view write_root;
};

// Preview transactions, annotation writes and blockers while keeping originals intact.
[[nodiscard]] KnowledgeResult<LegacyMigrationPlan> plan_legacy_knowledge_migration(
    const LegacyMigrationPlanView& input) noexcept;

} // namespace anatomia::knowledge
