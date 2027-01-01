#include "web_cache/graph_split.hpp"

#include "web/export/document.hpp"
#include "web_cache/log2.hpp"

#include <lapilli/crypto.hpp>
#include <lapilli/js_math.hpp>
#include <lapilli/ordered.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <span>
#include <string_view>
#include <unordered_map>
#include <unordered_set>

namespace anatomia::web_cache {
namespace {
using lapilli::text::js_compare;
using project::GraphViewMode;
using Counts = std::unordered_map<std::string, std::size_t>;
template <class T>
using Insertion = lapilli::OrderedMap<std::string, T>;

struct Members {
    std::size_t functions = 0;
    std::size_t classes = 0;
};

std::uint32_t clamp_count(std::size_t count) {
    return static_cast<std::uint32_t>(std::min<std::size_t>(count, UINT32_MAX));
}

double edge_width(double cap, std::size_t count) {
    return lapilli::js_math::js_min(cap, 1 + js_log2(clamp_count(count)));
}

std::string edge_label(std::size_t count) {
    return count > 1 ? "×" + std::to_string(count) : std::string{};
}

std::size_t represented(const web::VisEdge& edge) { return edge.member_edge_count.value_or(1); }
std::size_t represented(const GraphSlice::Edge& edge) {
    if (const auto* const* inner = std::get_if<const web::VisEdge*>(&edge))
        return represented(**inner);
    return std::get<GraphSlice::BoundaryEdge>(edge).count;
}

// A node for a whole group, sized by the logarithm of its members.
Json overview_node(std::string_view id, std::string_view name, std::size_t members,
                   std::string_view color, std::string_view note) {
    const double scaled = 10 + js_log2(clamp_count(std::max<std::size_t>(1, members))) * 3.5;
    std::string title{name};
    title += "\nmembers: " + std::to_string(members);
    title += note;
    return {{"id", id},
            {"label", name},
            {"title", std::move(title)},
            {"group", name},
            {"color",
             {{"background", color},
              {"border", "#30363d"},
              {"highlight", {{"background", "#ffffff"}, {"border", "#58a6ff"}}}}},
            {"size", lapilli::js_math::js_round(lapilli::js_math::js_min(44, scaled))},
            {"font", {{"color", "#e1e4e8"}, {"size", 11}}}};
}

std::vector<std::pair<std::string, Members>> sorted_groups(const web::VisData& data) {
    Insertion<Members> groups;
    const auto of = [&](const std::string& name) -> Members& {
        if (!groups.has(name)) groups.set(name, {});
        return *groups.get(name);
    };
    for (const auto& node : data.nodes) ++of(node.group).functions;
    for (const auto& node : data.views.class_view.nodes) ++of(node.group).classes;
    std::vector<std::pair<std::string, Members>> rows{groups.begin(), groups.end()};
    std::ranges::stable_sort(
        rows, [](const auto& a, const auto& b) { return js_compare(a.first, b.first) < 0; });
    return rows;
}

std::string color_of(const web::ColorMap& colors, const std::string& group,
                     std::string_view fallback) {
    const auto* color = colors.get(group);
    return color != nullptr ? *color : std::string{fallback};
}

struct GroupEdge {
    std::string from;
    std::string to;
    std::size_t count = 0;
};

// The connections between groups, limited per source group and then in total.
struct GroupEdges {
    std::vector<GroupEdge> kept;
    std::size_t pruned = 0;
};

GroupEdges strongest_connections(const web::VisData& data) {
    std::unordered_map<std::string_view, const std::string*> group_of;
    for (const auto& node : data.nodes) group_of.insert_or_assign(node.id, &node.group);
    Insertion<Insertion<std::size_t>> pairs;
    std::size_t total = 0;
    for (const auto& edge : data.edges) {
        const auto from = group_of.find(edge.from);
        const auto to = group_of.find(edge.to);
        if (from == group_of.end() || to == group_of.end()) continue;
        if (from->second->empty() || to->second->empty() || *from->second == *to->second) continue;
        if (!pairs.has(*from->second)) pairs.set(*from->second, {});
        auto& row = *pairs.get(*from->second);
        if (auto* count = row.get(*to->second)) {
            ++*count;
        } else {
            row.set(*to->second, 1);
            ++total;
        }
    }
    GroupEdges result;
    for (const auto& [from, row] : pairs) {
        std::vector<GroupEdge> list;
        for (const auto& [to, count] : row) list.push_back({from, to, count});
        std::ranges::stable_sort(list, [](const GroupEdge& a, const GroupEdge& b) {
            if (a.count != b.count) return a.count > b.count;
            return js_compare(a.to, b.to) < 0;
        });
        for (auto& edge : std::span{list}.first(std::min(list.size(), kOverviewEdgesPerGroup)))
            result.kept.push_back(std::move(edge));
    }
    // The Node comparator never reaches its third key, so equal sources keep the order above.
    std::ranges::stable_sort(result.kept, [](const GroupEdge& a, const GroupEdge& b) {
        if (a.count != b.count) return a.count > b.count;
        return js_compare(a.from, b.from) < 0;
    });
    if (result.kept.size() > kOverviewEdgeCap) result.kept.resize(kOverviewEdgeCap);
    result.pruned = total - result.kept.size();
    return result;
}

// Slices of one view while its edges are being distributed.
struct SliceBuild {
    GraphSlice slice;
    Insertion<std::size_t> neighbours;
    Insertion<GraphSlice::BoundaryEdge> boundary;
};

class SliceBuilder {
public:
    SliceBuilder(const web::VisGraphView& view, GraphViewMode mode,
                 std::span<const std::string> groups)
        : view_(view), colors_(web::build_group_color_map(groups)) {
        for (const auto& node : view.nodes) {
            group_of_.insert_or_assign(node.id, &node.group);
            nodes_[node.group].push_back(&node);
        }
        rank_nodes();
        for (const auto& name : groups) {
            index_.emplace(name, builds_.size());
            auto& slice = builds_.emplace_back().slice;
            slice.key = slice_key(name);
            slice.name = name;
            slice.mode = mode;
            select_nodes(slice);
        }
    }

    [[nodiscard]] std::vector<GraphSlice> run() {
        for (const auto& edge : view_.edges) distribute(edge);
        std::vector<GraphSlice> slices;
        slices.reserve(builds_.size());
        for (auto& build : builds_) slices.push_back(finish(build));
        return slices;
    }

private:
    void rank_nodes() {
        for (const auto& edge : view_.edges) {
            degree_[edge.from] += represented(edge);
            degree_[edge.to] += represented(edge);
        }
    }

    [[nodiscard]] std::size_t degree(const web::VisNode* node) const {
        const auto found = degree_.find(node->id);
        return found == degree_.end() ? 0 : found->second;
    }

    // Keep the most connected nodes instead of an arbitrary prefix in source order.
    void select_nodes(GraphSlice& slice) {
        slice.nodes = nodes_[slice.name];
        slice.total_node_count = slice.nodes.size();
        const auto by_id = [](const web::VisNode* a, const web::VisNode* b) {
            return js_compare(a->id, b->id) < 0;
        };
        std::ranges::stable_sort(slice.nodes, [&](const web::VisNode* a, const web::VisNode* b) {
            if (degree(a) != degree(b)) return degree(a) > degree(b);
            return by_id(a, b);
        });
        if (slice.nodes.size() > kSliceNodeCap) slice.nodes.resize(kSliceNodeCap);
        std::ranges::stable_sort(slice.nodes, by_id);
        slice.pruned_node_count = slice.total_node_count - slice.nodes.size();
        for (const auto* node : slice.nodes) selected_.insert(node->id);
    }

    [[nodiscard]] SliceBuild* build_of(const std::string& node) {
        const auto group = group_of_.find(node);
        if (group == group_of_.end() || group->second->empty()) return nullptr;
        return &builds_.at(index_.at(*group->second));
    }

    void distribute(const web::VisEdge& edge) {
        auto* from = build_of(edge.from);
        auto* to = build_of(edge.to);
        if (from == nullptr || to == nullptr) return;
        const auto weight = represented(edge);
        const bool has_from = selected_.contains(edge.from);
        const bool has_to = selected_.contains(edge.to);
        from->slice.total_edge_count += weight;
        if (from == to) {
            if (has_from && has_to) from->slice.edges.emplace_back(&edge);
            return;
        }
        to->slice.total_edge_count += weight;
        if (has_from) cross(*from, {edge.from, to->slice.name, true, weight});
        if (has_to) cross(*to, {edge.to, from->slice.name, false, weight});
    }

    // One edge per node and neighbour, so a hub does not draw hundreds of lines.
    static void cross(SliceBuild& build, GraphSlice::BoundaryEdge edge) {
        const auto count = edge.count;
        const auto add = [&](std::size_t* known) {
            if (known != nullptr) *known += count;
            return known != nullptr;
        };
        if (!add(build.neighbours.get(edge.neighbour))) build.neighbours.set(edge.neighbour, count);
        const auto key = edge.node + '\0' + edge.neighbour + '\0' + (edge.outgoing ? 'o' : 'i');
        auto* known = build.boundary.get(key);
        if (!add(known != nullptr ? &known->count : nullptr))
            build.boundary.set(key, std::move(edge));
    }

    static void select_edges(std::vector<GraphSlice::Edge>& edges) {
        if (edges.size() <= kSliceEdgeCap) return;
        struct Row {
            std::size_t weight;
            std::string from;
            std::string to;
            std::string label;
            GraphSlice::Edge edge;
        };
        std::vector<Row> rows;
        rows.reserve(edges.size());
        for (auto& edge : edges) {
            if (const auto* const* inner = std::get_if<const web::VisEdge*>(&edge)) {
                rows.push_back(
                    {represented(edge), (*inner)->from, (*inner)->to, (*inner)->label, edge});
                continue;
            }
            auto& outer = std::get<GraphSlice::BoundaryEdge>(edge);
            const auto pseudo = boundary_node_id(slice_key(outer.neighbour));
            rows.push_back({outer.count, outer.outgoing ? outer.node : pseudo,
                            outer.outgoing ? pseudo : outer.node, edge_label(outer.count),
                            std::move(edge)});
        }
        std::ranges::stable_sort(rows, [](const Row& a, const Row& b) {
            if (a.weight != b.weight) return a.weight > b.weight;
            if (const int order = js_compare(a.from, b.from); order != 0) return order < 0;
            if (const int order = js_compare(a.to, b.to); order != 0) return order < 0;
            return js_compare(a.label, b.label) < 0;
        });
        edges.clear();
        for (auto& row : std::span{rows}.first(kSliceEdgeCap)) edges.push_back(std::move(row.edge));
    }

    [[nodiscard]] GraphSlice finish(SliceBuild& build) const {
        auto& slice = build.slice;
        std::vector<GraphSlice::BoundaryEdge> crossing;
        for (auto& [key, edge] : build.boundary) crossing.push_back(std::move(edge));
        std::ranges::stable_sort(crossing, [](const auto& a, const auto& b) {
            if (a.count != b.count) return a.count > b.count;
            if (const int order = js_compare(a.node, b.node); order != 0) return order < 0;
            return js_compare(a.neighbour, b.neighbour) < 0;
        });
        for (auto& edge : crossing) slice.edges.emplace_back(std::move(edge));
        select_edges(slice.edges);
        std::size_t kept = 0;
        std::unordered_set<std::string> used;
        for (const auto& edge : slice.edges) {
            kept += represented(edge);
            if (const auto* outer = std::get_if<GraphSlice::BoundaryEdge>(&edge))
                used.insert(outer->neighbour);
        }
        slice.pruned_edge_count = slice.total_edge_count - std::min(kept, slice.total_edge_count);
        auto names = build.neighbours.keys();
        std::ranges::stable_sort(names, lapilli::text::JsLess{});
        for (const auto& name : names)
            if (used.contains(name))
                slice.boundary.push_back(
                    {name, color_of(colors_, name, "#484f58"), *build.neighbours.get(name)});
        return std::move(slice);
    }

    const web::VisGraphView& view_;
    web::ColorMap colors_;
    std::unordered_map<std::string_view, const std::string*> group_of_;
    std::unordered_map<std::string, std::vector<const web::VisNode*>> nodes_;
    Counts degree_;
    std::unordered_set<std::string_view> selected_;
    std::vector<SliceBuild> builds_;
    std::unordered_map<std::string, std::size_t> index_;
};

Json encode_boundary(const GraphSlice::BoundaryEdge& edge) {
    const auto pseudo = boundary_node_id(slice_key(edge.neighbour));
    return {{"from", edge.outgoing ? edge.node : pseudo},
            {"to", edge.outgoing ? pseudo : edge.node},
            {"label", edge_label(edge.count)},
            {"arrows", "to"},
            {"font", {{"size", 8}, {"color", "#6e7681"}, {"strokeWidth", 0}}},
            {"color", {{"color", "#8b949e"}, {"opacity", 0.4}}},
            {"width", edge_width(4, edge.count)},
            {"memberEdgeCount", edge.count}};
}

Json encode_summary(const web::VisSummary& summary) {
    Json row = {{"title", summary.title},
                {"fileCount", summary.file_count},
                {"funcCount", summary.func_count},
                {"nodeCount", summary.node_count},
                {"edgeCount", summary.edge_count},
                {"groupCount", summary.group_count},
                {"unresolvedCount", summary.unresolved_count}};
    if (summary.view_mode) row["viewMode"] = mode_name(*summary.view_mode);
    return row;
}
} // namespace

std::string slice_key(std::string_view group) {
    return lapilli::crypto::sha256_hex(group).substr(0, 16);
}

std::string boundary_node_id(std::string_view key) { return "@group:" + std::string{key}; }

std::string_view mode_name(GraphViewMode mode) noexcept {
    return mode == GraphViewMode::Class ? "class" : "function";
}

Json encode(const GraphSlice& slice) {
    auto nodes = Json::array();
    for (const auto* node : slice.nodes) nodes.push_back(web::detail::node_json(*node));
    auto edges = Json::array();
    for (const auto& edge : slice.edges) {
        if (const auto* const* inner = std::get_if<const web::VisEdge*>(&edge))
            edges.push_back(web::detail::edge_json(**inner));
        else
            edges.push_back(encode_boundary(std::get<GraphSlice::BoundaryEdge>(edge)));
    }
    auto boundary = Json::array();
    for (const auto& row : slice.boundary)
        boundary.push_back(overview_node(boundary_node_id(slice_key(row.group)), row.group,
                                         row.count, row.color,
                                         "\n隣接グループ（ダブルクリックで移動）"));
    return {{"schema", "graph-slice-v1"},
            {"key", slice.key},
            {"name", slice.name},
            {"mode", mode_name(slice.mode)},
            {"nodes", std::move(nodes)},
            {"edges", std::move(edges)},
            {"boundary", std::move(boundary)},
            {"totalNodeCount", slice.total_node_count},
            {"totalEdgeCount", slice.total_edge_count},
            {"prunedNodeCount", slice.pruned_node_count},
            {"prunedEdgeCount", slice.pruned_edge_count}};
}

Json build_graph_overview(const web::VisData& data) {
    const auto groups = sorted_groups(data);
    const auto connections = strongest_connections(data);
    std::vector<std::string> names;
    for (const auto& [name, members] : groups) names.push_back(name);
    const auto colors = web::build_group_color_map(names);
    auto refs = Json::array();
    auto nodes = Json::array();
    for (const auto& [name, members] : groups) {
        const auto key = slice_key(name);
        nodes.push_back(overview_node(key, name, members.functions,
                                      color_of(colors, name, "#8b949e"),
                                      "\nダブルクリックでズームイン"));
        refs.push_back({{"key", key},
                        {"name", name},
                        {"functionCount", members.functions},
                        {"classCount", members.classes}});
    }
    auto edges = Json::array();
    for (const auto& edge : connections.kept)
        edges.push_back({{"from", slice_key(edge.from)},
                         {"to", slice_key(edge.to)},
                         {"label", edge_label(edge.count)},
                         {"arrows", "to"},
                         {"color", {{"color", "#58a6ff"}, {"opacity", 0.35}}},
                         {"width", edge_width(6, edge.count)},
                         {"memberEdgeCount", edge.count}});
    return {{"schema", "graph-overview-v1"},
            {"defaultView", mode_name(data.default_view)},
            {"summary", encode_summary(data.summary)},
            {"groups", std::move(refs)},
            {"overview", {{"nodes", std::move(nodes)}, {"edges", std::move(edges)}}},
            {"prunedEdgeCount", connections.pruned},
            {"unresolvedCount", data.summary.unresolved_count}};
}

GraphSlices build_graph_slices(const web::VisData& data) {
    std::vector<std::string> names;
    for (const auto& [name, members] : sorted_groups(data)) names.push_back(name);
    return {SliceBuilder{data, GraphViewMode::Function, names}.run(),
            SliceBuilder{data.views.class_view, GraphViewMode::Class, names}.run()};
}

} // namespace anatomia::web_cache
