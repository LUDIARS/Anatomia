// @spec feature: 決定的コード構造レビュー
#include "supply/metrics.hpp"

#include "graph/query.hpp"

#include <lapilli/text.hpp>

#include <algorithm>
#include <set>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace anatomia::supply {
namespace {
enum class Visit { Unseen, Active, Done };

struct Vertex {
    NodeMetrics metrics;
    std::set<std::string_view> domains;
    std::vector<Vertex*> children;
    Visit visit = Visit::Unseen;
    std::size_t longest = 0;
    std::size_t crossed = 0;
};

// Keys and domain names borrow immutable inputs for this call only.
using Vertices = std::unordered_map<std::string_view, Vertex>;

void record_edge(Vertices& nodes, const Edge& edge) {
    auto from = nodes.find(edge.from.value);
    auto to = nodes.find(edge.to.value);
    // Each existing endpoint contributes to degree, even for a dangling edge.
    if (from != nodes.end()) {
        ++from->second.metrics.fan_out;
        if (edge.kind == EdgeKind::Calls) ++from->second.metrics.cyclomatic;
        if (to != nodes.end()) from->second.children.push_back(&to->second);
    }
    if (to != nodes.end()) {
        ++to->second.metrics.fan_in;
        if (edge.kind == EdgeKind::Reads || edge.kind == EdgeKind::Writes)
            ++to->second.metrics.shared_state_fan_in;
    }
}

bool crosses_domain(const Vertex& start, const Vertex& end) {
    return std::ranges::none_of(start.domains,
                                [&](const auto& domain) { return end.domains.contains(domain); });
}

void reduce_depths(Vertex& node) {
    for (const auto* child : node.children) {
        // A back edge to an active ancestor counts once and terminates the path.
        const auto length = child->visit == Visit::Done ? child->longest + 1 : 1;
        node.longest = std::max(node.longest, length);
        if (crosses_domain(node, *child))
            node.crossed = std::max(node.crossed, length);
        else if (child->visit == Visit::Done && child->crossed > 0)
            node.crossed = std::max(node.crossed, child->crossed + 1);
    }
    node.visit = Visit::Done;
}

void traverse_depths(Vertex& root) {
    struct Frame {
        Vertex* node;
        std::size_t next;
    };
    std::vector<Frame> stack{{&root, 0}};
    root.visit = Visit::Active;
    while (!stack.empty()) {
        auto& frame = stack.back();
        if (frame.next == frame.node->children.size()) {
            reduce_depths(*frame.node);
            stack.pop_back();
            continue;
        }
        auto* child = frame.node->children.at(frame.next++);
        if (child->visit == Visit::Unseen) {
            child->visit = Visit::Active;
            stack.push_back({child, 0});
        }
    }
}
} // namespace

SupplyResult<std::vector<NodeMetrics>> compute_metrics(const graph::CodeGraphQuery& graph,
                                                       const DomainMembership& membership,
                                                       std::size_t max_depth) {
    // Borrow the two bulk sequences corresponding to allNodes() and edgesMatching({}).
    const auto& snapshot = graph.raw();
    Vertices nodes;
    nodes.reserve(snapshot.nodes.size());
    std::vector<Vertex*> order;
    order.reserve(snapshot.nodes.size());
    for (const auto& entry : snapshot.nodes) {
        const auto& id = entry.second.id;
        auto& vertex = nodes[id.value];
        vertex.metrics.anchor = id;
        vertex.metrics.cyclomatic = 1;
        order.push_back(&vertex);
    }
    for (const auto& [name, ids] : membership)
        for (const auto& id : ids) {
            auto found = nodes.find(id.value);
            if (found != nodes.end()) found->second.domains.insert(name);
        }
    for (const auto& edge : snapshot.edges) record_edge(nodes, edge);

    // DFS roots use JS anchor order. Children stay in the original edge order.
    std::ranges::sort(order, lapilli::text::JsLess{}, [](const Vertex* node) -> std::string_view {
        return node->metrics.anchor.value;
    });
    std::vector<NodeMetrics> out;
    out.reserve(order.size());
    for (auto* node : order) {
        if (node->visit == Visit::Unseen) traverse_depths(*node);
        auto& metrics = node->metrics;
        metrics.cross_domain_depth = std::min(node->crossed, max_depth);
        metrics.domain_overlap = node->domains.size();
        metrics.coupling = metrics.fan_in + metrics.fan_out;
        out.push_back(metrics);
    }
    return out;
}
} // namespace anatomia::supply
