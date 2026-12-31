#include "dynamic/viz/active.hpp"

#include <set>

namespace anatomia::dynamic {
ActiveOverlay build_active_overlay(std::span<const std::string> active_zone_set,
                                   std::span<const CodeNode> graph_nodes) {
    const std::set<std::string> active(active_zone_set.begin(), active_zone_set.end());
    ActiveOverlay result;
    for (const auto& node : graph_nodes) {
        auto& group = active.contains(node.id.value) ? result.lit_anchors : result.dim_anchors;
        group.push_back(node.id.value);
    }
    result.lit_count = result.lit_anchors.size();
    result.total_count = graph_nodes.size();
    return result;
}
} // namespace anatomia::dynamic
