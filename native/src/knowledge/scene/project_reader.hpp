#pragma once

#include "knowledge/error.hpp"
#include "knowledge/scene/types.hpp"

#include <string>

namespace anatomia::project {
struct Project;
} // namespace anatomia::project

namespace anatomia::knowledge {

// Locate the project log and the generated scene manifest under their shared write root.
struct SceneKnowledgePaths {
    std::string write_root;
    std::string knowledge_log_path;
    std::string generated_root;
    std::string manifest_path;
};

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
