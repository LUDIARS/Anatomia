// Domain: domain-modeling
#pragma once

#include <lapilli/ordered.hpp>

#include <string>
#include <vector>

namespace anatomia::integral {
struct SceneRef;
} // namespace anatomia::integral
namespace anatomia::screens {
struct ScreenGraph;
struct ScreenNode;
} // namespace anatomia::screens

namespace anatomia::scenes {

// Keys borrow node identity, including when multiple screens have identical names.
// The graph and its screen storage must remain alive and unmodified while using these keys.
using ScreenSceneIds = lapilli::OrderedMap<const screens::ScreenNode*, std::string>;
// Use the same unique IDs for shallow screen projection and reachability analysis.
[[nodiscard]] ScreenSceneIds assign_scene_ids(const screens::ScreenGraph& graph);
// Project each static screen to its scene label and sorted domain set.
[[nodiscard]] std::vector<integral::SceneRef> scenes_from_screen_graph(
    const screens::ScreenGraph& graph);

} // namespace anatomia::scenes
