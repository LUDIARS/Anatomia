#include "graph/traverse.hpp"

#include "graph/detail.hpp"

#include <lapilli/text.hpp>

#include <algorithm>
#include <map>

namespace anatomia::graph {
namespace {
struct AnchorLess {
    bool operator()(const AnchorId& left, const AnchorId& right) const {
        return lapilli::text::js_compare(left.value, right.value) < 0;
    }
};
using Frontier = std::map<AnchorId, ReachStep, AnchorLess>;
// Compute a complete next level before deciding whether a depth cap pruned the search.
Frontier next_level(const CodeGraphQuery& graph, const ReachResult& result,
                    std::span<const AnchorId> frontier, std::span<const EdgeKind> kinds,
                    std::size_t depth) {
    Frontier next;
    for (const auto& via : frontier) {
        for (const auto kind : kinds) {
            for (const auto& node : graph.neighbors(via, kind)) {
                // Parents and kinds are sorted, so the first shortest path wins both ties.
                if (!result.steps.has(node.id))
                    next.try_emplace(node.id, ReachStep{depth, via, kind});
            }
        }
    }
    return next;
}
} // namespace

ReachResult reach_from(const CodeGraphQuery& graph, std::span<const AnchorId> entries,
                       const ReachOptions& options) {
    auto kinds = options.edge_kinds.value_or(std::vector<EdgeKind>{EdgeKind::Calls});
    std::ranges::sort(kinds, {}, detail::kind_name);
    kinds.erase(std::unique(kinds.begin(), kinds.end()), kinds.end());
    std::vector<AnchorId> frontier(entries.begin(), entries.end());
    std::ranges::sort(frontier, AnchorLess{});
    frontier.erase(std::unique(frontier.begin(), frontier.end()), frontier.end());
    ReachResult result;
    for (const auto& id : frontier) result.steps.set(id, {});
    for (std::size_t depth = 1; !frontier.empty(); ++depth) {
        const auto next = next_level(graph, result, frontier, kinds, depth);
        if (next.empty()) break;
        if (options.max_depth && depth > *options.max_depth) {
            result.depth_limited = true;
            break;
        }
        frontier.clear();
        for (const auto& [id, step] : next) {
            result.steps.set(id, step);
            frontier.push_back(id);
        }
    }
    return result;
}
lapilli::OrderedSet<AnchorId> reach_closure(const CodeGraphQuery& graph,
                                            std::span<const AnchorId> entries,
                                            std::optional<std::size_t> max_depth) {
    const auto keys = reach_from(graph, entries, {std::nullopt, max_depth}).steps.keys();
    return {keys.begin(), keys.end()};
}
} // namespace anatomia::graph
