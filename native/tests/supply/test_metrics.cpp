// @spec feature: 決定的コード構造レビュー
#include "context/load_context.hpp"
#include "supply/metrics.hpp"

#include <lapilli/crypto.hpp>
#include <lapilli/fs.hpp>
#include <lapilli/json.hpp>
#include <lapilli/test/check.hpp>

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace anatomia::supply {
namespace {
Json oracle() {
    return lapilli::json::parse_strict(
        lapilli::fs::read_file_or_throw("golden/09/metrics.json", lapilli::unlimited));
}

Json rows(const SupplyResult<std::vector<NodeMetrics>>& result) {
    LAPILLI_CHECK(result.has_value());
    Json values = Json::array();
    for (const auto& item : *result) {
        values.push_back({{"anchor", item.anchor.value},
                          {"domainOverlap", item.domain_overlap},
                          {"sharedStateFanIn", item.shared_state_fan_in},
                          {"crossDomainDepth", item.cross_domain_depth},
                          {"cyclomatic", item.cyclomatic},
                          {"fanIn", item.fan_in},
                          {"fanOut", item.fan_out},
                          {"coupling", item.coupling}});
    }
    return values;
}

DomainMembership membership(const core::AnalysisContext& context) {
    DomainMembership result;
    if (context.domains) {
        for (const auto& domain : *context.domains) {
            result.set(domain.domain, domain.implementors);
        }
    }
    return result;
}

constexpr auto kContexts = "Both empty and detected membership match every Node context row";
LAPILLI_TEST(kContexts) {
    const auto data = oracle();
    LAPILLI_CHECK_EQ(data.at("contexts").size(), 2U);
    for (const auto& sample : data.at("contexts")) {
        const auto name = sample.at("name").get<std::string>();
        const auto context = tests::context::load_context(
            lapilli::fs::from_utf8("golden/context/" + name + ".json"));
        LAPILLI_CHECK(context.has_value());
        LAPILLI_CHECK_EQ(rows(compute_metrics(context->graph)), sample.at("empty"));
        LAPILLI_CHECK_EQ(rows(compute_metrics(context->graph, membership(*context))),
                         sample.at("detected"));
    }
}

constexpr auto kEdges = "Ordered cycles, parallel and dangling edges, overlap and depth caps";
LAPILLI_TEST(kEdges) {
    const auto data = oracle();
    LAPILLI_CHECK_EQ(data.at("samples").size(), 10U);
    for (const auto& sample : data.at("samples")) {
        const auto context =
            tests::context::parse_context(lapilli::json::stringify(sample.at("context")));
        LAPILLI_CHECK(context.has_value());
        const auto limit = sample.value("maxDepth", std::size_t{16});
        LAPILLI_CHECK_EQ(rows(compute_metrics(context->graph, membership(*context), limit)),
                         sample.at("expected"));
    }
}

constexpr auto kDeep = "A crossing beyond the cap is found before clamping, without recursion";
LAPILLI_TEST(kDeep) {
    const auto deep = oracle().at("deep");
    const auto count = deep.at("count").get<std::size_t>();
    LAPILLI_CHECK_EQ(count, 16384U);
    graph::CodeGraph raw;
    std::vector<AnchorId> prefix;
    for (std::size_t i = 0; i < count; ++i) {
        const AnchorId id{std::to_string(i)};
        CodeNode node;
        node.id = id;
        raw.nodes.set(id, std::move(node));
        if (i > 0) raw.edges.push_back({prefix.back(), id, EdgeKind::Calls});
        if (i + 1 < count) prefix.push_back(id);
    }
    const graph::InMemoryCodeGraph chain{std::move(raw)};
    DomainMembership domains;
    domains.set("prefix", std::move(prefix));
    for (const auto depth : {std::size_t{16}, count}) {
        const auto actual = rows(compute_metrics(chain, domains, depth));
        LAPILLI_CHECK_EQ(actual.size(), count);
        const auto digest = lapilli::crypto::sha256_hex(lapilli::json::stringify(actual));
        LAPILLI_CHECK_EQ(digest, deep.at(std::to_string(depth)).get<std::string>());
    }
}
} // namespace
} // namespace anatomia::supply
