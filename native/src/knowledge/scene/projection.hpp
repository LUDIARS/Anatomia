// Domain: domain-modeling
#pragma once

#include "knowledge/error.hpp"
#include "knowledge/scene/types.hpp"

#include <string>
#include <string_view>
#include <vector>

namespace anatomia::knowledge {

// Group the generated scene files with the manifest used for inspection.
struct SceneProjection {
    SceneManifest manifest;
    std::vector<GeneratedArtifact> artifacts;
};

// Render the scene and its resolved relationships as an OKF document.
[[nodiscard]] KnowledgeResult<std::string> render_scene_okf(const CanonicalScene& scene,
                                                            const CanonicalSceneGraph& graph);
// Build the manifest and generated files for a committed graph head.
[[nodiscard]] KnowledgeResult<SceneProjection> build_scene_projection(
    const CanonicalSceneGraph& graph, std::string_view knowledge_head);

} // namespace anatomia::knowledge
