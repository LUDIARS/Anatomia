// Domain: static-anatomy
#pragma once

#include "graph/build.hpp"

#include <cstddef>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace anatomia::graph {

// All supplied endpoint names and the edge kind must match.
struct EdgeFilter {
    std::optional<std::string> from_name;
    std::optional<std::string> to_name;
    std::optional<EdgeKind> kind;
};

// Absent depth and kinds mean unbounded traversal across all edge kinds.
struct TraversalOptions {
    enum class Direction { Outgoing, Incoming, Both };
    std::optional<std::size_t> max_depth;
    std::optional<std::vector<EdgeKind>> kinds;
    Direction direction = Direction::Outgoing;
};

// Incoming and outgoing edge counts after the same optional kind filter.
struct FanCounts {
    std::size_t fan_in = 0;
    std::size_t fan_out = 0;
};

// The single in-memory backend owns its data here. Consumers use const CodeGraphQuery&.
struct CodeGraphQuery {
    // Both references are borrowed from this graph, including after loading a fixture.
    [[nodiscard]] const CodeGraph& raw() const& noexcept { return graph_; }
    [[nodiscard]] const CodeGraph& raw() const&& = delete;
    // Borrow a node until the graph is destroyed or replaced. Missing anchors return nullptr.
    [[nodiscard]] const CodeNode* get_node(const AnchorId& id) const& {
        return graph_.nodes.get(id);
    }
    [[nodiscard]] const CodeNode* get_node(const AnchorId&) const&& = delete;

    // Enumerate nodes in insertion order.
    [[nodiscard]] std::vector<CodeNode> all_nodes() const;
    // Follow outgoing edges to their destination nodes.
    [[nodiscard]] std::vector<CodeNode> neighbors(
        const AnchorId& id, std::optional<EdgeKind> kind = std::nullopt) const;
    // Follow incoming edges back to their source nodes.
    [[nodiscard]] std::vector<CodeNode> predecessors(
        const AnchorId& id, std::optional<EdgeKind> kind = std::nullopt) const;
    // Read the outgoing index in stored order.
    [[nodiscard]] std::vector<Edge> edges_from(const AnchorId& id,
                                               std::optional<EdgeKind> kind = std::nullopt) const;
    // Read the incoming index in stored order.
    [[nodiscard]] std::vector<Edge> edges_to(const AnchorId& id,
                                             std::optional<EdgeKind> kind = std::nullopt) const;
    // Filter the original edge sequence by names and kind.
    [[nodiscard]] std::vector<Edge> edges_matching(const EdgeFilter& filter) const;
    // Count both directions for one anchor.
    [[nodiscard]] FanCounts fan_counts(const AnchorId& id,
                                       std::optional<EdgeKind> kind = std::nullopt) const;
    // Enumerate reachable nodes in breadth-first order, excluding the start node.
    [[nodiscard]] std::vector<CodeNode> reachable(
        const AnchorId& id, const TraversalOptions& options = TraversalOptions{}) const;
    // Test reachability, including the zero-length path to the start node.
    [[nodiscard]] bool is_reachable(const AnchorId& from, const AnchorId& to,
                                    const TraversalOptions& options = TraversalOptions{}) const;

protected:
    CodeGraphQuery() = default;
    explicit CodeGraphQuery(CodeGraph graph) : graph_(std::move(graph)) {}
    CodeGraphQuery(const CodeGraphQuery&) = default;
    CodeGraphQuery(CodeGraphQuery&&) noexcept = default;
    CodeGraphQuery& operator=(const CodeGraphQuery&) = default;
    CodeGraphQuery& operator=(CodeGraphQuery&& other) noexcept = default;
    ~CodeGraphQuery() = default;

private:
    CodeGraph graph_;
};

} // namespace anatomia::graph
