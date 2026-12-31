#include "knowledge/scene/sync.hpp"

#include "knowledge/scene/projection.hpp"
#include "knowledge/sync.hpp"

namespace anatomia::knowledge {
KnowledgeResult<SceneSyncResult> sync_canonical_scenes(const SceneSyncRequest& request) noexcept {
    return detail::sync_graph<SceneSyncResult>(request, request.graph, "scene",
                                               "scene-definition:" + request.graph.project_id,
                                               build_scene_projection);
}
} // namespace anatomia::knowledge
