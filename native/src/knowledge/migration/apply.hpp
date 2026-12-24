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

// Borrow the caller's project, approval and manifest data through the migration call.
struct LegacyMigrationApplyView {
    const project::Project& project;
    const LegacyMigrationApplyRequest& request;
    std::string_view knowledge_log_path;
    const std::optional<SceneManifest>& scene_manifest;
    std::span<const std::string> scene_manifest_stale_reasons;
    std::string_view write_root;
};

// Recheck the plan against current inputs before applying a confirmed import.
[[nodiscard]] KnowledgeResult<LegacyMigrationApplyResult> apply_legacy_knowledge_migration(
    const LegacyMigrationApplyView& input) noexcept;

} // namespace anatomia::knowledge
