#include "web/export/document.hpp"
#include "web/export/entrypoint_vis.hpp"

#include <lapilli/test/check.hpp>

#include <fstream>
#include <iterator>

namespace anatomia::web {
namespace {
Json fixture(const std::string& name) {
    std::ifstream file("07/" + name + ".json", std::ios::binary);
    LAPILLI_CHECK(file.is_open());
    return lapilli::json::parse(std::string{std::istreambuf_iterator<char>{file}, {}});
}
constexpr auto kDocument =
    "standalone graph bytes for both Node projections, including mixed-case closing script text";
LAPILLI_TEST(kDocument) {
    for (const std::string name : {"market", "recovery"}) {
        const auto graph = fixture("export-graph-" + name);
        const auto title = graph.at("title").get<std::string>();
        LAPILLI_CHECK_EQ(detail::render_document(title, graph.at("view")),
                         graph.at("html").get<std::string>());
        const auto expected = fixture("export-entrypoints-" + name);
        const auto structure = fixture("structure-" + name);
        entrypoints::EntryPointGraph forest;
        for (const auto& item : structure.at("graph").at("unrooted")) {
            forest.unrooted.push_back({item.at("anchor").get<std::string>(),
                                       item.at("name").get<std::string>(),
                                       item.at("path").get<std::string>()});
        }
        LAPILLI_CHECK(!forest.unrooted.empty());
        const auto actual = detail::graph_payload(build_entry_point_vis_data(forest, title));
        LAPILLI_CHECK(actual == expected.at("view"));
        LAPILLI_CHECK_EQ(detail::render_document(title, actual),
                         expected.at("html").get<std::string>());
    }
}

constexpr auto kRooted = "explicit root and unresolved frontier preserve distinct edges and styles";
LAPILLI_TEST(kRooted) {
    entrypoints::EntryPointGraph graph;
    auto& root = graph.entries.emplace_back();
    root.id = "start";
    root.classes.push_back(entrypoints::EntryClass::Process);
    auto& record = graph.nodes.emplace_back();
    record.anchor = root.id;
    record.path = "main.cpp";
    record.name = "main";
    record.frontier.push_back({"run", "Client", UnresolvedReason::ExternalType});
    auto& child = graph.nodes.emplace_back();
    child.anchor = "other";
    child.reached_from.push_back(root.id);
    child.distance.set(root.id, 2);
    graph.edges.push_back({root.id, child.anchor, EdgeKind::Calls, {root.id}});
    const auto view = build_entry_point_vis_data(graph, "entry");
    LAPILLI_CHECK_EQ(view.nodes.size(), 3U);
    LAPILLI_CHECK_EQ(view.nodes.at(2).size, 16);
    LAPILLI_CHECK_EQ(view.nodes.at(2).group, "process");
    LAPILLI_CHECK_EQ(view.edges.size(), 2U);
    LAPILLI_CHECK(view.edges.front().dashes.value_or(false));
    LAPILLI_CHECK(!view.edges.back().dashes);
    LAPILLI_CHECK_EQ(view.nodes.at(1).title, "unresolved call (external-type) on Client");
    LAPILLI_CHECK_EQ(view.summary.unresolved_count, 1U);
}
} // namespace
} // namespace anatomia::web
