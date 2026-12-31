#include "domains/retune/graph_stats.hpp"

#include "common/js/node_path.hpp"
#include "core/analyze.hpp"
#include "supply/metrics.hpp"

#include <lapilli/ordered.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <utility>

namespace anatomia::domains::retune {
namespace {
#ifdef _WIN32
namespace path = node_path::win32;
#else
namespace path = node_path::posix;
#endif

std::string posix_path(std::string value) {
    std::ranges::replace(value, '\\', '/');
    return value;
}

// The repository-relative path, or the raw path when there is no current directory to resolve by.
std::string relative_path(const CodeNode& node, std::string_view repo) {
    auto relative = path::relative(repo, node.source_range.file_path);
    return posix_path(relative ? std::move(*relative) : node.source_range.file_path);
}
} // namespace

Expected<std::vector<NodeSummary>, RetuneDiagnostic> summarize_nodes(
    const core::AnalysisContext& ctx) {
    const auto metrics = supply::compute_metrics(ctx.graph);
    if (!metrics)
        return Unexpected{RetuneDiagnostic{RetuneError::Analysis, metrics.error().message}};
    lapilli::OrderedMap<std::string, const supply::NodeMetrics*> by_anchor;
    for (const auto& row : *metrics) by_anchor.set(row.anchor.value, &row);
    std::vector<NodeSummary> result;
    for (const auto& node : ctx.graph.all_nodes()) {
        NodeSummary summary{.id = node.id.value,
                            .name = node.name,
                            .rel_path = relative_path(node, ctx.repo_path),
                            .dir = {},
                            .cyclomatic = 1};
        if (const auto* row = by_anchor.get(node.id.value)) {
            summary.cyclomatic = static_cast<double>((*row)->cyclomatic);
            summary.fan_in = static_cast<double>((*row)->fan_in);
            summary.fan_out = static_cast<double>((*row)->fan_out);
        }
        summary.dir = posix_path(path::dirname(summary.rel_path));
        summary.coupling = summary.fan_in + summary.fan_out;
        summary.size = node_size(summary.cyclomatic, summary.fan_in, summary.fan_out);
        result.push_back(std::move(summary));
    }
    std::ranges::stable_sort(result, std::greater{}, &NodeSummary::size);
    return result;
}

double node_size(double cyclomatic, double fan_in, double fan_out) noexcept {
    return cyclomatic + fan_in + fan_out;
}

double percentile(std::span<const double> values, double fraction) {
    if (values.empty()) return 0;
    // Node indexes with NaN and compares sizes with undefined, so no node is large.
    if (std::isnan(fraction)) return fraction;
    std::vector<double> sorted(values.begin(), values.end());
    std::ranges::sort(sorted);
    const auto rank = std::ceil(fraction * static_cast<double>(values.size()));
    if (!(rank > 1)) return sorted.front();
    if (rank >= static_cast<double>(values.size())) return sorted.back();
    return sorted[static_cast<std::size_t>(rank) - 1];
}

SizeSplit classify_by_size(std::span<const NodeSummary> nodes, double fraction) {
    std::vector<double> sizes;
    sizes.reserve(nodes.size());
    for (const auto& node : nodes) sizes.push_back(node.size);
    SizeSplit result;
    result.threshold = percentile(sizes, fraction);
    for (const auto& node : nodes) {
        const bool large = node.size >= result.threshold && node.size > 0;
        (large ? result.large : result.small).push_back(node);
    }
    return result;
}

// Stable sorts retain source order on ties both within a directory and across directories.
std::vector<DirStat> dir_stats(std::span<const NodeSummary> nodes) {
    constexpr std::size_t kRepresentatives = 5;
    lapilli::OrderedMap<std::string, std::vector<const NodeSummary*>> groups;
    for (const auto& node : nodes) {
        if (auto* group = groups.get(node.dir))
            group->push_back(&node);
        else
            groups.set(node.dir, {&node});
    }
    std::vector<DirStat> result;
    for (auto& [dir, group] : groups) {
        std::ranges::stable_sort(group, std::greater{}, &NodeSummary::size);
        DirStat stat{.dir = dir, .node_count = group.size(), .representatives = {}};
        for (const auto* node : group) {
            stat.total_size += node->size;
            if (stat.representatives.size() < kRepresentatives)
                stat.representatives.push_back(node->name);
        }
        result.push_back(std::move(stat));
    }
    std::ranges::stable_sort(result, std::greater{}, &DirStat::total_size);
    return result;
}

} // namespace anatomia::domains::retune
