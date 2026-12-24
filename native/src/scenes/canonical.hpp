// Domain: domain-modeling
#pragma once

#include "knowledge/scene/types.hpp"

namespace anatomia::integral {
class SceneModel;
} // namespace anatomia::integral

namespace anatomia::scenes {

// Project live scenes to the compatibility model, preferring annotated labels.
[[nodiscard]] integral::SceneModel scene_model_from_inspection(
    const knowledge::SceneInspection& inspection);

} // namespace anatomia::scenes
