// @spec feature: 決定的コード構造レビュー
#include "supply/hotspots.hpp"

#include "core/analyze.hpp"
#include "frameworks/scan_text.hpp"
#include "supply/metrics.hpp"
#include "supply/verify_inputs.hpp"

#include <algorithm>
#include <utility>

namespace anatomia::supply {
SupplyResult<std::vector<HotspotRow>> build_hotspots(const core::AnalysisContext& ctx,
                                                     std::size_t top_n) {
    auto metrics = compute_metrics(ctx.graph, membership_of(ctx));
    if (!metrics) return Unexpected{metrics.error()};
    std::ranges::stable_sort(*metrics, [](const auto& left, const auto& right) {
        if (left.coupling != right.coupling) return left.coupling > right.coupling;
        return left.cyclomatic > right.cyclomatic;
    });
    if (metrics->size() > top_n) metrics->resize(top_n);
    std::vector<HotspotRow> rows;
    rows.reserve(metrics->size());
    for (const auto& item : *metrics) {
        HotspotRow row{.anchor = item.anchor,
                       .name = item.anchor.value,
                       .file = {},
                       .line = 0,
                       .coupling = item.coupling,
                       .cyclomatic = item.cyclomatic,
                       .fan_in = item.fan_in,
                       .fan_out = item.fan_out,
                       .domain_overlap = item.domain_overlap,
                       .cross_domain_depth = item.cross_domain_depth};
        if (const auto* node = ctx.graph.get_node(item.anchor)) {
            row.name = node->name;
            row.file = frameworks::scan::relative(ctx.repo_path, node->source_range.file_path);
            row.line = node->source_range.start.line;
        }
        rows.push_back(std::move(row));
    }
    return rows;
}
} // namespace anatomia::supply
