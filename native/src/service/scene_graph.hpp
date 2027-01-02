// Domain: delivery-surface
// @spec scene.graph.read
#pragma once

#include "common/expected.hpp"
#include "knowledge/scene/types.hpp"
#include "project/analysis_desk.hpp"
#include "service/entrance.hpp"

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace anatomia::service {

using SceneRow = knowledge::SceneInspection::Scene;

enum class SceneProblem {
    // The project folder or its records cannot be read.
    Unreadable,
    // A reference is ambiguous, or two scenes share an id.
    Conflict,
    // The code changed after its analysis.
    SourceChanged
};

// The scenes at one revision of the code, tombstones included.
struct SceneSet {
    std::string source_revision;
    std::vector<SceneRow> scenes;
};

struct StoredScenes : SceneSet {
    // Whether the project has stored scenes at all.
    bool present = false;
    // Why they do not describe the current code. Empty when they do.
    std::vector<std::string> stale_reasons;
    std::optional<std::string> knowledge_head;
};

// Where the scenes come from. Neither function writes.
struct SceneSource {
    std::function<Expected<StoredScenes, SceneProblem>(const project::Project&)> read;
    std::function<Expected<SceneSet, SceneProblem>(
        const project::Project&, const project::DeskAnalysis&, const StoredScenes&)>
        derive;
};

// The operation `scene.graph.read`. The desk must outlive its jobs.
[[nodiscard]] Offer offer_scene_graph(project::AnalysisDesk& desk, SceneSource source);

} // namespace anatomia::service
