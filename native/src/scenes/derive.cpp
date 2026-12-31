#include "scenes/derive.hpp"

#include "common/js/node_path.hpp"
#include "core/analyze.hpp"
#include "domains/core/detect.hpp"
#include "graph/traverse.hpp"
#include "scenes/from_screens.hpp"
#include "screens/types.hpp"

#include <lapilli/text.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <set>

namespace anatomia::scenes {
namespace {
#ifdef _WIN32
namespace paths = node_path::win32;
#else
namespace paths = node_path::posix;
#endif
using Names = std::set<std::string, lapilli::text::JsLess>;
struct SceneIndex {
    std::map<std::string, std::vector<AnchorId>> anchors;
    std::map<std::string, Names> owners;
    std::map<std::string, std::string> first;
    ScreenSceneIds ids;
};
SceneResult<SceneIndex> scene_index(const core::AnalysisContext& ctx,
                                    const screens::ScreenGraph& graph) {
    SceneIndex result;
    if (ctx.domains)
        for (const auto& domain : *ctx.domains) {
            if (!domains::is_semantic_detection_result(domain)) continue;
            for (const auto& id : domain.implementors)
                result.owners[id.value].insert(domain.domain);
        }
    for (const auto& file : ctx.files) {
        auto relative = paths::relative(ctx.repo_path, file.path);
        if (!relative)
            return Unexpected{SceneFailure{SceneError::Analysis,
                                           std::string{node_path::to_string(relative.error())}}};
        std::ranges::replace(*relative, '\\', '/');
        std::vector<AnchorId> anchors;
        for (const auto& fn : file.functions)
            if (fn.id) anchors.push_back(*fn.id);
        if (!anchors.empty()) result.anchors[*relative] = std::move(anchors);
    }
    result.ids = assign_scene_ids(graph);
    for (const auto& item : graph.screens)
        result.first.try_emplace(item.name, *result.ids.get(&item));
    return result;
}

std::optional<std::size_t> depth_limit(std::optional<double> depth) {
    if (!depth || std::isnan(*depth) ||
        *depth >= static_cast<double>(std::numeric_limits<std::size_t>::max()))
        return {};
    if (*depth <= 0) return 0;
    return static_cast<std::size_t>(std::floor(*depth));
}

DerivedScene project_screen(const core::AnalysisContext& ctx, const SceneIndex& index,
                            const screens::ScreenNode& node, const DeriveOptions& options) {
    std::span<const AnchorId> entries;
    const auto file = index.anchors.find(node.file);
    if (!node.file.empty() && file != index.anchors.end()) entries = file->second;
    const auto closure = graph::reach_closure(ctx.graph, entries, depth_limit(options.max_depth));
    Names active(node.domains.begin(), node.domains.end());
    DerivedScene scene;
    scene.direct_domains.assign(active.begin(), active.end());
    for (const auto& id : closure) {
        const auto owners = index.owners.find(id.value);
        if (owners != index.owners.end())
            active.insert(owners->second.begin(), owners->second.end());
    }
    scene.id = *index.ids.get(&node);
    scene.label = node.name;
    if (node.route && !node.route->empty()) *scene.label += " (" + *node.route + ")";
    scene.file = node.file;
    scene.kind = node.kind;
    scene.stack = node.stack;
    scene.route = node.route;
    scene.domains.assign(active.begin(), active.end());
    scene.entry_functions = entries.size();
    scene.reached_functions = closure.size();
    Names transitions;
    for (const auto& target : node.navigates_to) {
        const auto key = index.first.find(target);
        if (key != index.first.end()) transitions.insert(key->second);
    }
    scene.transitions.assign(transitions.begin(), transitions.end());
    return scene;
}
} // namespace

SceneResult<DerivedSceneGraph> derive_scenes(const core::AnalysisContext& ctx,
                                             const screens::ScreenGraph& graph,
                                             const DeriveOptions& options) {
    const auto index = scene_index(ctx, graph);
    if (!index) return Unexpected{index.error()};
    DerivedSceneGraph result;
    Names covered;
    for (const auto& node : graph.screens) {
        auto scene = project_screen(ctx, *index, node, options);
        if (scene.entry_functions != 0) ++result.summary.with_entries;
        result.summary.transitions += scene.transitions.size();
        covered.insert(scene.domains.begin(), scene.domains.end());
        result.scenes.push_back(std::move(scene));
    }
    std::ranges::sort(result.scenes, lapilli::text::JsLess{}, &DerivedScene::id);
    result.summary.total = result.scenes.size();
    result.summary.domains_covered = covered.size();
    return result;
}
} // namespace anatomia::scenes
