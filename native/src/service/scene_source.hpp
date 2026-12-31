// Domain: delivery-surface
// @spec scene.graph.read
#pragma once

#include "service/scene_graph.hpp"

namespace anatomia::service {

// The stored scenes of a project and the ones that its current code gives. Nothing is written.
// The desk must outlive the source.
[[nodiscard]] SceneSource make_scene_source(const project::AnalysisDesk& desk);

} // namespace anatomia::service
