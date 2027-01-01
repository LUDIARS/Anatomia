#pragma once

#include "web_cache/graph_split.hpp"
#include "web_cache/types.hpp"

#include <memory>
#include <optional>
#include <string>

namespace anatomia::core {
struct AnalysisContext;
} // namespace anatomia::core
namespace anatomia::integral {
class SceneModel;
} // namespace anatomia::integral
namespace anatomia::knowledge {
struct KnowledgeGraph;
struct SceneInspection;
} // namespace anatomia::knowledge
namespace anatomia::screens {
struct ScreenGraph;
} // namespace anatomia::screens
namespace anatomia::web {
struct VisData;
} // namespace anatomia::web

namespace anatomia::web_cache {

// What a prepare run read from the project's knowledge. The inputs are borrowed for the call, and
// a view whose inputs are absent is empty.
struct BuildOptions {
    std::optional<std::string> project_id;
    const integral::SceneModel* scene_model = nullptr;
    const knowledge::SceneInspection* scene_inspection = nullptr;
    const screens::ScreenGraph* screen_graph = nullptr;
    const knowledge::DomainCorrespondenceQuery* correspondence = nullptr;
    const knowledge::KnowledgeGraph* knowledge_state = nullptr;
};

// The views by name in wire form, and the two domain views that the locator reads.
struct WebCacheBuild {
    // Owned here because the slices borrow its nodes and edges.
    std::unique_ptr<const web::VisData> graph;
    GraphSlices slices;
    BusinessDomainView business;
    ProgramDomainView program;
    Json bundle;
};

// Build every view of the panel from one analyzed context. The module partition is computed once
// and shared, since its walk over all edges is the expensive step.
[[nodiscard]] CacheResult<WebCacheBuild> build_web_cache(const core::AnalysisContext& ctx,
                                                         const BuildOptions& options = {});

// The domain view alone, for the live route of the panel.
[[nodiscard]] CacheResult<Json> build_domain_view(const core::AnalysisContext& ctx);

} // namespace anatomia::web_cache
