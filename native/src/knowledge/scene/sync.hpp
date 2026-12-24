// Domain: domain-modeling
#pragma once

#include "knowledge/artifact_writer.hpp"
#include "knowledge/error.hpp"
#include "knowledge/scene/types.hpp"

#include <optional>
#include <string>

namespace anatomia::knowledge {

// Supply a graph, destination and current revision callback for guarded publication.
struct SceneSyncRequest {
    CanonicalSceneGraph graph;
    std::string knowledge_log_path;
    std::string generated_root;
    std::optional<std::string> expected_head;
    ReadSourceRevision read_current_source_revision;
};

// Keep the committed head even if publishing the projection fails.
struct SceneSyncResult {
    static constexpr bool kCanonicalCommitted = true;
    std::optional<KnowledgeTransaction> transaction;
    std::string knowledge_head;
    bool canonical_changed = false;
    SceneManifest manifest;
    bool projections_stale = false;
    std::optional<GeneratedWriteResult> projection;
    std::optional<std::string> projection_error;
};

// Synchronize the derived scene set and refresh the generated files.
[[nodiscard]] KnowledgeResult<SceneSyncResult> sync_canonical_scenes(
    const SceneSyncRequest& request) noexcept;

} // namespace anatomia::knowledge
