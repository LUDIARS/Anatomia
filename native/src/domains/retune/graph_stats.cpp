#include "domains/retune/graph_stats.hpp"

#include <lapilli/ordered.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <utility>

namespace anatomia::domains::retune {

double node_size(double cyclomatic, double fan_in, double fan_out) noexcept {
    return cyclomatic + fan_in + fan_out;
}

double percentile(std::span<const double> values, double fraction) {
    if (values.empty()) return 0;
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
