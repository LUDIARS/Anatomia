#pragma once

#include "knowledge/scene/types.hpp"

namespace anatomia::knowledge {

// Resolve scene paths for the selected project.
[[nodiscard]] KnowledgeResult<SceneKnowledgePaths> scene_knowledge_paths(
    const project::Project& project);
// Compute the project source revision used for scene freshness checks.
[[nodiscard]] KnowledgeResult<std::string> compute_scene_source_revision(
    const project::Project& project) noexcept;
// Inspect the stored projection and its annotations against current project state.
[[nodiscard]] KnowledgeResult<SceneInspection> read_project_scene_inspection(
    const project::Project& project) noexcept;

} // namespace anatomia::knowledge
