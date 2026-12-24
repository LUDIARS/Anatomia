// Domain: domain-modeling
#pragma once

#include "knowledge/application/entrypoint_application.hpp"
#include "knowledge/application/scene_application.hpp"
#include "knowledge/migration/types.hpp"

#include <optional>
#include <string>
#include <vector>

namespace anatomia::knowledge {

// Report the current log revision and the reasons a scene rebuild may be needed.
struct KnowledgeStatusReport {
    enum class SceneProjectionState { Current, Stale, Missing };
    std::string project_id;
    std::optional<std::string> knowledge_head;
    std::optional<std::string> source_revision;
    bool rebuild_required = false;
    SceneProjectionState scene_projection{};
    std::vector<std::string> stale_reasons;
};

// Coordinate project knowledge operations through a single project port.
class KnowledgeApplicationService {
public:
    // Validate the project write location before exposing any of its applications.
    [[nodiscard]] static KnowledgeResult<KnowledgeApplicationService> create(
        KnowledgeProjectPort port);
    // Borrowed applications live as long as the caller keeps this service alive and unmoved.
    [[nodiscard]] DomainKnowledgeApplication& domains() & noexcept;
    [[nodiscard]] SceneKnowledgeApplication& scenes() & noexcept;
    [[nodiscard]] EntryPointKnowledgeApplication& entrypoints() & noexcept;
    // Compare the stored projections to the current log and source revisions.
    [[nodiscard]] KnowledgeResult<KnowledgeStatusReport> status() const;
    // Preview legacy imports and conflicts before accepting a migration.
    [[nodiscard]] KnowledgeResult<LegacyMigrationPlan> plan_legacy_migration() const;
    // Recheck the reviewed fingerprint and head before writing any migration records.
    [[nodiscard]] KnowledgeResult<LegacyMigrationApplyResult> apply_legacy_migration(
        const LegacyMigrationApplyRequest& request);

private:
    KnowledgeApplicationService(KnowledgeProjectPort port, DomainKnowledgeApplication domains);
    KnowledgeProjectPort port_;
    DomainKnowledgeApplication domains_;
    SceneKnowledgeApplication scenes_;
    EntryPointKnowledgeApplication entrypoints_;
};

} // namespace anatomia::knowledge
