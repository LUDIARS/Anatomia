#pragma once

#include "graph/query.hpp"

#include <span>

namespace anatomia::graph {
// Distance and predecessor in a deterministic shortest-path tree.
struct ReachStep {
    std::size_t distance = 0;
    std::optional<AnchorId> via;
    std::optional<EdgeKind> via_kind;
};
// An absent kind list selects calls. An explicit empty list selects no edges.
struct ReachOptions {
    std::optional<std::vector<EdgeKind>> edge_kinds;
    std::optional<std::size_t> max_depth;
};
// Depth is limited only when another step would discover an unseen node.
struct ReachResult {
    lapilli::OrderedMap<AnchorId, ReachStep> steps;
    bool depth_limited = false;
};
// Include the entries and visit each distance level in ascending anchor order.
[[nodiscard]] ReachResult reach_from(const CodeGraphQuery& graph, std::span<const AnchorId> entries,
                                     const ReachOptions& options = ReachOptions{});
// Return just the transitive closure along calls, including the entry set.
[[nodiscard]] lapilli::OrderedSet<AnchorId> reach_closure(
    const CodeGraphQuery& graph, std::span<const AnchorId> entries,
    std::optional<std::size_t> max_depth = std::nullopt);
} // namespace anatomia::graph
