#pragma once

#include "modules/types.hpp"
#include "web_cache/types.hpp"

namespace anatomia::core {
struct AnalysisContext;
} // namespace anatomia::core
namespace anatomia::integral {
class SceneModel;
} // namespace anatomia::integral

namespace anatomia::web_cache {

// Scene, then domain slice, then module. Every module carries its size, its violations and the
// modules that it reaches. An empty model gives a payload without scenes.
[[nodiscard]] Json build_scene_modules(const core::AnalysisContext& ctx,
                                       const modules::ModuleEvaluation& evaluation,
                                       const modules::ModuleIndex& index,
                                       const integral::SceneModel& scenes);

} // namespace anatomia::web_cache
