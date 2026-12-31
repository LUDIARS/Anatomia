#include "../knowledge/derive_cases.hpp"
#include "core/analyze.hpp"
#include "scenes/derive.hpp"

namespace anatomia::scenes {
namespace {
constexpr auto kReach =
    "resolve duplicate screen names, entry counts and reachable functions at two depths";
LAPILLI_TEST(kReach) {
    const auto expected = knowledge::cases::derive_fixture().at("reach");
    auto screens = knowledge::cases::screen_fixture();
    screens.screens.back().navigates_to = {"Overview", "Overview", "missing"};
    core::AnalysisContext context{};
    context.repo_path = "/repo";
    graph::CodeGraph code;
    for (const std::string id : {"a", "b"}) {
        FileNode file{};
        file.path = "/repo/src/" + id + ".ts";
        FunctionNode fn;
        fn.id = AnchorId{id};
        file.functions.push_back(fn);
        context.files.push_back(file);
        CodeNode node;
        node.id = AnchorId{id};
        node.name = id;
        code.nodes.set(node.id, node);
    }
    const Edge edge{AnchorId{"a"}, AnchorId{"b"}, EdgeKind::Calls};
    code.edges.push_back(edge);
    code.adjacency.set(edge.from, {edge});
    code.reverse_adjacency.set(edge.to, {edge});
    context.graph = graph::InMemoryCodeGraph{std::move(code)};
    for (std::size_t i = 0; i < 2; ++i) {
        const auto result =
            derive_scenes(context, screens, i == 0 ? DeriveOptions{} : DeriveOptions{0}).value();
        const auto& row = expected.at(i);
        LAPILLI_CHECK_EQ(result.summary.total, row.at("scenes").size());
        LAPILLI_CHECK_EQ(result.summary.domains_covered,
                         row.at("summary").at("domainsCovered").get<std::size_t>());
        LAPILLI_CHECK_EQ(result.summary.with_entries, 2U);
        LAPILLI_CHECK_EQ(result.summary.transitions, 1U);
        for (std::size_t j = 0; j < result.scenes.size(); ++j) {
            const auto& scene = result.scenes.at(j);
            const auto& item = row.at("scenes").at(j);
            LAPILLI_CHECK_EQ(scene.id, knowledge::cases::field(item, "id"));
            LAPILLI_CHECK_EQ(scene.label.value(), knowledge::cases::field(item, "label"));
            LAPILLI_CHECK_EQ(scene.reached_functions,
                             item.at("reachedFunctions").get<std::size_t>());
            LAPILLI_CHECK(scene.transitions ==
                          item.at("transitions").get<std::vector<std::string>>());
            LAPILLI_CHECK(scene.domains == item.at("domains").get<std::vector<std::string>>());
        }
    }
}
} // namespace
} // namespace anatomia::scenes
