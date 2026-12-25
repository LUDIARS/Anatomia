#include "graph/in_memory.hpp"

#include <algorithm>
#include <deque>
#include <set>

namespace anatomia::graph {
namespace {
std::span<const Edge> edges(const CodeGraph::Adjacency& index, const AnchorId& id) {
    if (const auto* list = index.get(id)) {
        return *list;
    }
    return {};
}
std::vector<Edge> select_edges(std::span<const Edge> input, std::optional<EdgeKind> kind) {
    std::vector<Edge> result;
    for (const auto& edge : input)
        if (!kind || edge.kind == kind) result.push_back(edge);
    return result;
}
std::size_t count_edges(std::span<const Edge> input, std::optional<EdgeKind> kind) {
    if (!kind) return input.size();
    return static_cast<std::size_t>(std::ranges::count(input, *kind, &Edge::kind));
}
} // namespace

std::vector<CodeNode> CodeGraphQuery::all_nodes() const {
    std::vector<CodeNode> nodes;
    nodes.reserve(raw().nodes.size());
    for (const auto& [id, node] : raw().nodes) nodes.push_back(node);
    return nodes;
}
std::vector<CodeNode> CodeGraphQuery::neighbors(const AnchorId& id,
                                                std::optional<EdgeKind> kind) const {
    std::vector<CodeNode> result;
    for (const auto& edge : edges(raw().adjacency, id)) {
        if (kind && edge.kind != kind) continue;
        if (const auto* node = get_node(edge.to)) {
            result.push_back(*node);
        }
    }
    return result;
}
std::vector<CodeNode> CodeGraphQuery::predecessors(const AnchorId& id,
                                                   std::optional<EdgeKind> kind) const {
    std::vector<CodeNode> result;
    for (const auto& edge : edges(raw().reverse_adjacency, id)) {
        if (kind && edge.kind != kind) continue;
        if (const auto* node = get_node(edge.from)) {
            result.push_back(*node);
        }
    }
    return result;
}
std::vector<Edge> CodeGraphQuery::edges_from(const AnchorId& id,
                                             std::optional<EdgeKind> kind) const {
    return select_edges(edges(raw().adjacency, id), kind);
}
std::vector<Edge> CodeGraphQuery::edges_to(const AnchorId& id, std::optional<EdgeKind> kind) const {
    return select_edges(edges(raw().reverse_adjacency, id), kind);
}
// Apply all supplied names to the original edge stream, preserving its global order.
std::vector<Edge> CodeGraphQuery::edges_matching(const EdgeFilter& filter) const {
    const auto matches = [this](const AnchorId& id, const std::optional<std::string>& name) {
        if (!name || name->empty()) return true;
        const auto* node = get_node(id);
        return node && node->name == *name;
    };
    std::vector<Edge> result;
    for (const auto& edge : raw().edges) {
        if (filter.kind && edge.kind != filter.kind) continue;
        if (matches(edge.from, filter.from_name) && matches(edge.to, filter.to_name))
            result.push_back(edge);
    }
    return result;
}
FanCounts CodeGraphQuery::fan_counts(const AnchorId& id, std::optional<EdgeKind> kind) const {
    return {count_edges(edges(raw().reverse_adjacency, id), kind),
            count_edges(edges(raw().adjacency, id), kind)};
}
// Both-direction queries examine outgoing edges first. Visit each anchor only once.
std::vector<CodeNode> CodeGraphQuery::reachable(const AnchorId& id,
                                                const TraversalOptions& options) const {
    using Direction = TraversalOptions::Direction;
    std::vector<CodeNode> result;
    std::set<AnchorId> visited{id};
    std::deque<std::pair<AnchorId, std::size_t>> queue{{id, 0}};
    while (!queue.empty()) {
        auto [current, depth] = std::move(queue.front());
        queue.pop_front();
        if (options.max_depth && depth >= *options.max_depth) continue;
        const auto visit = [&](const CodeGraph::Adjacency& index) {
            for (const auto& edge : edges(index, current)) {
                if (options.kinds && !std::ranges::contains(*options.kinds, edge.kind)) continue;
                const auto& next =
                    options.direction == Direction::Incoming ||
                            (options.direction == Direction::Both && edge.to == current)
                        ? edge.from
                        : edge.to;
                if (!visited.insert(next).second) continue;
                if (const auto* node = get_node(next)) {
                    result.push_back(*node);
                }
                queue.emplace_back(next, depth + 1);
            }
        };
        if (options.direction != Direction::Incoming) visit(raw().adjacency);
        if (options.direction != Direction::Outgoing) visit(raw().reverse_adjacency);
    }
    return result;
}
bool CodeGraphQuery::is_reachable(const AnchorId& from, const AnchorId& to,
                                  const TraversalOptions& options) const {
    return from == to || std::ranges::contains(reachable(from, options), to, &CodeNode::id);
}
} // namespace anatomia::graph
