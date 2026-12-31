#pragma once

#include "web_cache/types.hpp"

#include <optional>
#include <string>

namespace anatomia::core {
struct AnalysisContext;
} // namespace anatomia::core
namespace anatomia::knowledge {
struct KnowledgeGraph;
struct SceneInspection;
} // namespace anatomia::knowledge
namespace anatomia::screens {
struct ScreenGraph;
} // namespace anatomia::screens

namespace anatomia::web_cache {

// Optional inputs are borrowed for the call. Knowledge only colors the graph, and the scenes only
// link an entry to the scenes that reach it.
struct EntryPointViewOptions {
    std::optional<std::string> project_id;
    const screens::ScreenGraph* screens = nullptr;
    const knowledge::KnowledgeGraph* knowledge_state = nullptr;
    const knowledge::SceneInspection* scene_inspection = nullptr;
};

// Derive the entry graph once, so that opening its tab never does.
[[nodiscard]] CacheResult<Json> build_entrypoint_view(
    const core::AnalysisContext& ctx,
    const EntryPointViewOptions& options = EntryPointViewOptions{});

} // namespace anatomia::web_cache
