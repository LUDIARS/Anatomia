#include "web_cache/entrypoint_view.hpp"

#include "core/analyze.hpp"
#include "entrypoints/coloring.hpp"
#include "entrypoints/derive.hpp"
#include "entrypoints/detect.hpp"
#include "entrypoints/json.hpp"
#include "knowledge/code_symbol.hpp"
#include "knowledge/scene/types.hpp"

#include <lapilli/text.hpp>

#include <set>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace anatomia::web_cache {
namespace {
using SceneIds = std::set<std::string, lapilli::text::JsLess>;

// Resolves an entry to the scenes whose reach contains its symbol.
class SceneLinks {
public:
    SceneLinks(const core::AnalysisContext& ctx, const knowledge::SceneInspection& inspection)
        : ctx_(ctx), manifest_(inspection.manifest) {
        for (const auto& scene : inspection.scenes)
            if (!scene.tombstone)
                for (const auto& symbol : scene.reached_code_symbol_ids)
                    by_symbol_[symbol].insert(scene.id);
        for (const auto& fn : ctx.functions)
            if (fn.id && !fn.id->value.empty()) functions_.insert_or_assign(fn.id->value, &fn);
    }

    // Throws std::runtime_error with the message of the failed symbol description.
    [[nodiscard]] std::vector<std::string> of(const std::string& anchor) const {
        const auto fn = functions_.find(anchor);
        if (fn == functions_.end()) return {};
        const auto& source = *fn->second;
        const auto symbol = knowledge::describe_code_symbol(
            manifest_.project_id, ctx_.repo_path,
            {source.id, source.name, source.signature, source.signature_shape, source.source_range},
            manifest_.source_revision);
        if (!symbol) throw std::runtime_error(symbol.error().message);
        const auto found = by_symbol_.find(symbol->symbol_id);
        if (found == by_symbol_.end()) return {};
        return {found->second.begin(), found->second.end()};
    }

private:
    const core::AnalysisContext& ctx_;
    const knowledge::SceneManifest& manifest_;
    std::unordered_map<std::string, SceneIds> by_symbol_;
    std::unordered_map<std::string_view, const FunctionNode*> functions_;
};
} // namespace

CacheResult<Json> build_entrypoint_view(const core::AnalysisContext& ctx,
                                        const EntryPointViewOptions& options) {
    const auto manifest = entrypoints::detect_entry_points(ctx, {.screens = options.screens});
    if (!manifest) return Unexpected{CacheError{manifest.error().message}};
    const auto coloring = entrypoints::build_coloring(ctx, options.knowledge_state);
    const auto graph =
        entrypoints::derive_entry_point_graph({.project_id = options.project_id.value_or("web"),
                                               .source_revision = "web-cache",
                                               .context = ctx,
                                               .manifest = *manifest,
                                               .coloring = &coloring});
    if (!graph) return Unexpected{CacheError{graph.error().message}};
    std::optional<SceneLinks> scenes;
    if (options.scene_inspection != nullptr) scenes.emplace(ctx, *options.scene_inspection);
    auto payload = entrypoints::graph_json(*graph);
    // The identity of the derivation is no part of the view.
    for (const auto* name :
         {"schemaVersion", "projectId", "sourceRevision", "definitionFingerprint"})
        payload.erase(name);
    try {
        for (auto& entry : payload.at("entries"))
            entry["sceneIds"] = scenes
                                    ? scenes->of(entry.at("symbol").at("anchor").get<std::string>())
                                    : std::vector<std::string>{};
    } catch (const std::runtime_error& error) {
        return Unexpected{CacheError{error.what()}};
    }
    return payload;
}

} // namespace anatomia::web_cache
