#include "entrypoints/context.hpp"

#include "entrypoints/coloring.hpp"
#include "entrypoints/config.hpp"
#include "entrypoints/derive.hpp"
#include "entrypoints/detect.hpp"
#include "entrypoints/names.hpp"
#include "frameworks/scan_text.hpp"

#include <cmath>
#include <map>

namespace anatomia::entrypoints {
Expected<EntryPointGraph, EntryPointFailure> entry_point_graph_for(
    const core::AnalysisContext& ctx) {
    // AnalysisContext is borrowed and may be recycled at the same address. Do not retain
    // caller storage or return a graph for a previous repository snapshot.
    const auto manifest = detect_entry_points(ctx);
    if (!manifest) return Unexpected{manifest.error()};
    const auto coloring = build_coloring(ctx);
    return derive_entry_point_graph({"context", "context", ctx, *manifest, &coloring});
}

Expected<std::vector<NearestEntry>, EntryPointFailure> nearest_entries_for(
    const core::AnalysisContext& ctx, const std::optional<AnchorId>& anchor, double limit) {
    std::vector<NearestEntry> result;
    if (!anchor) return result;
    const auto graph = entry_point_graph_for(ctx);
    if (!graph) return Unexpected{graph.error()};
    const auto it = std::ranges::find(graph->nodes, anchor->value, &EntryPointNode::anchor);
    if (it == graph->nodes.end()) return result;
    std::map<std::string, const EntryPointSummary*> entries;
    for (const auto& entry : graph->entries) entries[entry.id] = &entry;
    for (const auto& id : it->reached_from) {
        if (!entries.contains(id)) continue;
        const auto& summary = *entries.at(id);
        std::vector<std::string> names;
        for (const auto kind : summary.classes) names.emplace_back(detail::class_name(kind));
        result.push_back({id, std::move(names), summary.symbol.name, summary.symbol.path,
                          it->distance.get_copy(id).value_or(0)});
    }
    std::stable_sort(result.begin(), result.end(), [](const auto& a, const auto& b) {
        if (a.distance != b.distance) return b.distance > a.distance;
        return frameworks::scan::compare(a.entry_id, b.entry_id) < 0;
    });
    const auto size = static_cast<double>(result.size());
    auto count = std::isnan(limit) ? 0 : std::trunc(limit);
    if (count < 0) count += size;
    result.resize(static_cast<std::size_t>(std::clamp(count, 0.0, size)));
    return result;
}
} // namespace anatomia::entrypoints
