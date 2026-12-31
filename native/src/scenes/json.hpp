#pragma once

#include "common/types.hpp"
#include "knowledge/scene/types.hpp"
#include "scenes/derive.hpp"
#include "scenes/error.hpp"

namespace anatomia::scenes {

[[nodiscard]] Json encode(const DerivedScene& scene);
[[nodiscard]] Json encode(const DerivedSceneGraph& graph);

// The legacy view { derived, manual, merged }: curated records verbatim, laid over the derived
// scenes with the same id. Curated text without a domain list fails like the Node model.
[[nodiscard]] SceneResult<Json> scene_layers_json(const DerivedSceneGraph& derived,
                                                  const Json& manual);

// The same view of a canonical projection, for panels that predate the knowledge log.
[[nodiscard]] Json compatibility_json(const knowledge::SceneInspection& inspection);

} // namespace anatomia::scenes
