#include "graph/override_dispatch.hpp"
#include "graph/symbol_lookup.hpp"
#include "graph/traverse.hpp"
#include "graph/view_projection.hpp"
#include "support.hpp"

#include <algorithm>
#include <array>

namespace anatomia::graph {
namespace {
std::string kind(EdgeKind edge) {
    switch (edge) {
        case EdgeKind::Calls: return "calls";
        case EdgeKind::Reads: return "reads";
        case EdgeKind::Writes: return "writes";
        default: throw lapilli::test::Failure("unexpected edge kind");
    }
}

Json anchor(const std::optional<AnchorId>& id) {
    if (id) return id->value;
    return nullptr;
}
void hits(const std::vector<SymbolHit>& result, const Json& expected) {
    Json found = Json::array();
    for (const auto& hit : result) {
        found.push_back({{"name", hit.name},
                         {"signature", hit.signature},
                         {"filePath", hit.file_path},
                         {"startLine", hit.start_line},
                         {"endLine", hit.end_line},
                         {"anchor", anchor(hit.anchor)},
                         {"fanIn", hit.fan_in},
                         {"fanOut", hit.fan_out}});
    }
    LAPILLI_CHECK_EQ(found, expected);
}
void symbols(const core::AnalysisContext& ctx, const Json& sample) {
    const auto index = build_symbol_index(ctx.functions).value();
    using Mode = SymbolLookupOptions::Mode;
    for (const auto& query : sample.at("queries")) {
        const auto name = query.at("input").get<std::string>();
        hits(find_symbol(index, ctx.graph, name).value(), query.at("find"));
        hits(find_symbol(index, ctx.graph, name, {Mode::Prefix, 3}).value(), query.at("prefix"));
        hits(find_symbol(index, ctx.graph, name, {Mode::Substring, 7}).value(),
             query.at("substring"));
        hits(callers_of(ctx.functions, ctx.graph, name).value(), query.at("callers"));
        hits(callees_of(ctx.functions, ctx.graph, name).value(), query.at("callees"));
    }
}
void reach(const ReachResult& result, const Json& expected) {
    LAPILLI_CHECK_EQ(result.depth_limited, expected.at("depthLimited").get<bool>());
    Json steps = Json::array();
    for (const auto& [id, step] : result.steps) {
        steps.push_back(Json::array(
            {id.value,
             {{"distance", step.distance},
              {"via", anchor(step.via)},
              {"viaKind", step.via_kind ? Json(kind(*step.via_kind)) : Json(nullptr)}}}));
    }
    LAPILLI_CHECK_EQ(steps, expected.at("steps"));
}
void traversal(const CodeGraphQuery& graph, const Json& sample) {
    using Direction = TraversalOptions::Direction;
    const auto entries = cases::ids(sample.at("entries"));
    reach(reach_from(graph, entries), sample.at("reach"));
    reach(reach_from(graph, entries,
                     {std::vector{EdgeKind::Writes, EdgeKind::Calls, EdgeKind::Reads}, 1}),
          sample.at("bounded"));
    const auto closure = reach_closure(graph, entries);
    LAPILLI_CHECK_EQ(closure.values(), cases::ids(sample.at("closure")));
    const auto ids = [](const std::vector<CodeNode>& nodes) {
        std::vector<AnchorId> result;
        for (const auto& node : nodes) result.push_back(node.id);
        return result;
    };
    LAPILLI_CHECK_EQ(ids(graph.all_nodes()), graph.raw().nodes.keys());
    for (const auto& row : sample.at("reachable")) {
        AnchorId id{row.at(0).get<std::string>()};
        LAPILLI_CHECK(graph.get_node(id));
        LAPILLI_CHECK(graph.is_reachable(id, id));
        LAPILLI_CHECK_EQ(ids(graph.reachable(id)), cases::ids(row.at(1)));
        LAPILLI_CHECK_EQ(
            ids(graph.reachable(id, {std::nullopt, std::nullopt, Direction::Incoming})),
            cases::ids(row.at(2)));
        LAPILLI_CHECK_EQ(
            ids(graph.reachable(id, {2, std::vector{EdgeKind::Calls}, Direction::Both})),
            cases::ids(row.at(3)));
        LAPILLI_CHECK_EQ(graph.fan_counts(id).fan_in, graph.edges_to(id).size());
        LAPILLI_CHECK_EQ(graph.fan_counts(id).fan_out, graph.edges_from(id).size());
        LAPILLI_CHECK_EQ(graph.predecessors(id, EdgeKind::Calls).size(),
                         graph.edges_to(id, EdgeKind::Calls).size());
    }
}
void dispatch(const CodeGraph& graph, const Json& expected) {
    const auto items = resolve_override_dispatch(graph);
    LAPILLI_CHECK_EQ(items.size(), expected.size());
    for (std::size_t i = 0; i < items.size(); ++i) {
        const auto& item = items[i];
        const auto& row = expected.at(i);
        LAPILLI_CHECK_EQ(item.target.value, row.at("target").get<std::string>());
        LAPILLI_CHECK_EQ(anchor(item.base), row.at("base"));
        const std::array labels{"base-call", "abstract-call", "unresolved-call"};
        LAPILLI_CHECK_EQ(row.at("via"), labels.at(static_cast<std::size_t>(item.via)));
        LAPILLI_CHECK_EQ(row.contains("receiverType"), item.receiver_type.has_value());
        if (item.receiver_type)
            LAPILLI_CHECK_EQ(*item.receiver_type, row.at("receiverType").get<std::string>());
    }
}
void projection(const core::AnalysisContext& ctx, const Json& expected) {
    const auto view =
        project_class_view(ctx.repo_path, ctx.files, ctx.functions, ctx.graph.raw().edges).value();
    LAPILLI_CHECK_EQ(view.nodes.size(), expected.at("nodes").size());
    for (std::size_t i = 0; i < view.nodes.size(); ++i) {
        const auto& node = view.nodes[i];
        const auto& row = expected.at("nodes").at(i);
        LAPILLI_CHECK_EQ(node.id, row.at("id").get<std::string>());
        LAPILLI_CHECK_EQ(node.name, row.at("name").get<std::string>());
        LAPILLI_CHECK_EQ(node.kind == NodeKind::Class ? "class" : "function", row.at("kind"));
        LAPILLI_CHECK_EQ(node.member_anchors, cases::ids(row.at("memberAnchors")));
        const auto& range = row.at("sourceRange");
        const auto position = [](const Json& entry) {
            return SourcePosition{entry.at("line").get<std::size_t>(),
                                  entry.at("column").get<std::size_t>()};
        };
        cases::same_range(node.source_range,
                          {position(range.at("start")), position(range.at("end")),
                           range.at("filePath").get<std::string>()});
    }
    Json edges = Json::array();
    for (const auto& edge : view.edges)
        edges.push_back({{"from", edge.from},
                         {"to", edge.to},
                         {"kind", kind(edge.kind)},
                         {"memberEdgeCount", edge.member_edge_count}});
    LAPILLI_CHECK_EQ(edges, expected.at("edges"));
}
constexpr auto kQuery =
    "Node order for find, callers, callees, reachability, dispatch and class projection";
LAPILLI_TEST(kQuery) {
    const auto data = cases::oracle();
    for (const std::string name : {"market", "recovery", "sample"}) {
        auto ctx = cases::context(data, name);
        ctx.graph = InMemoryCodeGraph{build_graph(ctx.files).value()};
        const auto& expected = data.at(name);
        symbols(ctx, expected);
        traversal(ctx.graph, expected);
        dispatch(ctx.graph.raw(), expected.at("dispatch"));
        projection(ctx, expected.at("projection"));
    }
}
constexpr auto kTies = "Parent and edge-kind ties are independent from in-memory discovery order";
LAPILLI_TEST(kTies) {
    CodeGraph raw;
    for (const std::string name : {"a", "b", "c", "d"}) {
        CodeNode node;
        node.id = {name};
        node.name = name;
        raw.nodes.set(node.id, node);
        raw.adjacency.set(node.id, {});
        raw.reverse_adjacency.set(node.id, {});
    }
    const auto add = [&](const std::string& from, const std::string& to, EdgeKind edge_kind) {
        const Edge edge{{from}, {to}, edge_kind};
        raw.edges.push_back(edge);
        raw.adjacency.get(edge.from)->push_back(edge);
        raw.reverse_adjacency.get(edge.to)->push_back(edge);
    };
    add("a", "c", EdgeKind::Calls);
    add("a", "b", EdgeKind::Calls);
    add("c", "d", EdgeKind::Calls);
    add("b", "d", EdgeKind::Writes);
    add("b", "d", EdgeKind::Calls);
    add("d", "a", EdgeKind::Calls);
    const InMemoryCodeGraph graph{std::move(raw)};
    const std::array entries{AnchorId{"a"}, AnchorId{"a"}};
    const auto tree = reach_from(
        graph, entries, {std::vector{EdgeKind::Writes, EdgeKind::Calls, EdgeKind::Calls}, 2});
    LAPILLI_CHECK(!tree.depth_limited);
    LAPILLI_CHECK_EQ(tree.steps.size(), 4U);
    const auto* end = tree.steps.get({"d"});
    LAPILLI_CHECK(end && end->via == AnchorId{"b"} && end->via_kind == EdgeKind::Calls);
    LAPILLI_CHECK_EQ(graph.reachable({"a"}).at(0).name, "c");
    LAPILLI_CHECK(graph.is_reachable({"a"}, {"d"}));
    LAPILLI_CHECK(!graph.is_reachable({"a"}, {"d"}, {1, std::nullopt}));
    LAPILLI_CHECK(!graph.get_node({"missing"}));
    LAPILLI_CHECK_EQ(graph.edges_matching({"b", "d", EdgeKind::Writes}).size(), 1U);
    LAPILLI_CHECK_EQ(graph.edges_matching({std::nullopt, "d", std::nullopt}).size(), 3U);
    LAPILLI_CHECK_EQ(graph.edges_matching({"b", std::nullopt, std::nullopt}).size(), 2U);
    LAPILLI_CHECK(graph.reachable({"a"}, {std::nullopt, std::vector<EdgeKind>{}}).empty());
}
constexpr auto kMissing = "Unanchored symbols, exact matches and slice limits";
LAPILLI_TEST(kMissing) {
    std::vector<FunctionNode> functions(25);
    for (auto& fn : functions) fn.name = "AlphaBeta";
    functions.front().name = "Alpha";
    const auto index = build_symbol_index(functions).value();
    const InMemoryCodeGraph graph;
    const auto exact = find_symbol(index, graph, "Alpha").value();
    LAPILLI_CHECK_EQ(exact.size(), 1U);
    LAPILLI_CHECK(!exact.front().anchor && exact.front().fan_in == 0 && exact.front().fan_out == 0);
    LAPILLI_CHECK_EQ(find_symbol(index, graph, "alpha").value().size(), 20U);
    LAPILLI_CHECK_EQ(find_symbol(index, graph, "alpha", {SymbolLookupOptions::Mode::Substring, -1})
                         .value()
                         .size(),
                     24U);
    LAPILLI_CHECK(
        find_symbol(index, graph, "alpha", {SymbolLookupOptions::Mode::Prefix, 0}).value().empty());
}

constexpr auto kInvalidText =
    "Collation and case conversion failures propagate through public queries";
LAPILLI_TEST(kInvalidText) {
    const std::string invalid{"\xff"};
    const InMemoryCodeGraph graph;
    const auto find = find_symbol(SymbolIndex{}, graph, invalid);
    LAPILLI_CHECK(!find && find.error() == GraphError::InvalidEncoding);
    const auto callers = callers_of({}, graph, invalid);
    const auto callees = callees_of({}, graph, invalid);
    LAPILLI_CHECK(!callers && callers.error() == GraphError::InvalidEncoding);
    LAPILLI_CHECK(!callees && callees.error() == GraphError::InvalidEncoding);

    std::vector<FunctionNode> functions(2);
    functions.front().source_range.file_path = invalid;
    const auto index = build_symbol_index(functions);
    LAPILLI_CHECK(!index && index.error() == GraphError::InvalidEncoding);
    functions.front().id = AnchorId{invalid};
    functions.back().id = AnchorId{"valid"};
    const auto view = project_class_view("", {}, functions, {});
    LAPILLI_CHECK(!view && view.error() == GraphError::InvalidEncoding);
}
} // namespace
} // namespace anatomia::graph
