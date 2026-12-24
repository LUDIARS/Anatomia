#include "context/load_context.hpp"
#include "modules/cohesion.hpp"

#include <lapilli/test/check.hpp>

#include <fstream>
#include <iterator>

namespace anatomia::modules {
namespace {
constexpr auto kScores =
    "module cohesion, misfits and modularity for directory and class partitions";
LAPILLI_TEST(kScores) {
    for (const std::string name : {"market", "recovery"}) {
        const auto ctx = tests::context::load_context("context/" + name + ".json");
        LAPILLI_CHECK(ctx);
        std::ifstream file("07/modules-" + name + ".json", std::ios::binary);
        LAPILLI_CHECK(file.is_open());
        const auto partitions =
            lapilli::json::parse(std::string{std::istreambuf_iterator<char>{file}, {}});
        for (const auto& expected : partitions) {
            std::vector<ModuleUnit> modules;
            ModuleIndex index;
            for (const auto& raw : expected.at("modules")) {
                ModuleUnit unit;
                unit.id = raw.at("id").get<std::string>();
                for (const auto& id : raw.at("anchors")) {
                    const AnchorId anchor{id.get<std::string>()};
                    unit.anchors.push_back(anchor);
                    index.set(anchor, unit.id);
                }
                modules.push_back(std::move(unit));
            }
            const auto evaluation = evaluate_modules(
                modules, ctx->graph.raw().edges, index,
                [&](const AnchorId& id) {
                    const auto* node = ctx->graph.get_node(id);
                    LAPILLI_CHECK(node);
                    return node->name;
                },
                expected.at("granularity") == "class" ? ModuleGranularity::Class
                                                      : ModuleGranularity::Dir);
            LAPILLI_CHECK(expected.at("modularity") == evaluation.modularity);
            auto cohesion = Json::array();
            for (const auto& score : evaluation.cohesion) {
                cohesion.push_back({{"moduleId", score.module_id},
                                    {"internalEdges", score.internal_edges},
                                    {"outgoingExternal", score.outgoing_external},
                                    {"incomingExternal", score.incoming_external},
                                    {"cohesion", score.cohesion},
                                    {"size", score.size}});
            }
            LAPILLI_CHECK(expected.at("cohesion") == cohesion);
            auto misfits = Json::array();
            for (const auto& m : evaluation.misfits) {
                misfits.push_back({{"anchor", m.anchor.value},
                                   {"name", m.name},
                                   {"homeModule", m.home_module},
                                   {"attractedTo", m.attracted_to},
                                   {"homeTies", m.home_ties},
                                   {"attractedTies", m.attracted_ties}});
            }
            LAPILLI_CHECK(expected.at("misfits") == misfits);
        }
    }
}
} // namespace
} // namespace anatomia::modules
