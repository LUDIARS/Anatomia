#pragma once

#include "web_cache/types.hpp"

namespace anatomia::knowledge {
struct SceneInspection;
} // namespace anatomia::knowledge
namespace anatomia::screens {
struct ScreenGraph;
} // namespace anatomia::screens

namespace anatomia::web_cache {

// Shape the canonical scenes for the scene tab. No source is analyzed.
[[nodiscard]] Json build_scene_view(const knowledge::SceneInspection& inspection,
                                    const screens::ScreenGraph& screens,
                                    const knowledge::DomainCorrespondenceQuery& correspondence);

} // namespace anatomia::web_cache
