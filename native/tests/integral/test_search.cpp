#include "context/load_context.hpp"
#include "integral/agent.hpp"
#include "integral/query_json.hpp"
#include "integral/report_json.hpp"
#include "integral/search.hpp"

#include <lapilli/test/check.hpp>

#include <fstream>
#include <iterator>

namespace anatomia::integral {
namespace {
Json ids(const std::vector<AnchorId>& anchors) {
    auto items = Json::array();
    for (const auto& anchor : anchors) items.push_back(anchor.value);
    return items;
}

IntegralQuery query_from(const Json& raw) {
    const auto& entry = raw.at("entry");
    IntegralQuery query{};
    query.entry.ref = entry.at("ref").get<std::string>();
    const auto& scope = entry.at("scope");
    if (scope == "function")
        query.entry.scope = IntegralScope::Function;
    else if (scope == "domain")
        query.entry.scope = IntegralScope::Domain;
    else if (scope == "scene")
        query.entry.scope = IntegralScope::Scene;
    else
        LAPILLI_CHECK(false);
    if (raw.contains("graph")) {
        const auto& hint = raw.at("graph");
        auto& graph = query.graph.emplace();
        if (hint.contains("knownScenes"))
            graph.known_scenes = hint.at("knownScenes").get<std::vector<std::string>>();
        if (hint.contains("seedAnchors")) {
            graph.seed_anchors.emplace();
            for (const auto& id : hint.at("seedAnchors"))
                graph.seed_anchors->push_back({id.get<std::string>()});
        }
    }
    if (raw.contains("range")) {
        const auto& limits = raw.at("range");
        auto& range = query.range.emplace();
        if (limits.contains("maxHops")) range.max_hops = limits.at("maxHops").get<double>();
        if (limits.contains("maxNodes")) range.max_nodes = limits.at("maxNodes").get<double>();
        if (limits.contains("budgetMs")) range.budget_ms = limits.at("budgetMs").get<double>();
        const auto& climb = limits.at("climb");
        if (climb == "function") range.climb = IntegralRange::Climb::Function;
        if (climb == "scene") range.climb = IntegralRange::Climb::Scene;
        if (climb == "module") range.climb = IntegralRange::Climb::Module;
        LAPILLI_CHECK(detail::range_json(range) == limits);
    }
    return query;
}

void check_bundle(const IntegralResult& actual, const Json& expected) {
    LAPILLI_CHECK_EQ(actual.content_key, expected.at("contentKey").get<std::string>());
    LAPILLI_CHECK(expected.at("stopReason") == detail::stop_name(actual.stop_reason));
    LAPILLI_CHECK(expected.at("truncated") == actual.truncated);
    LAPILLI_CHECK(expected.at("seeds") == ids(actual.seeds));
    auto anchors = Json::array();
    for (const auto& a : actual.anchors)
        anchors.push_back({{"id", a.id.value},
                           {"name", a.name},
                           {"file", a.file},
                           {"line", a.line},
                           {"via", detail::via_name(a.via)}});
    LAPILLI_CHECK(anchors == expected.at("anchors"));
    auto modules = Json::array();
    for (const auto& m : actual.modules)
        modules.push_back({{"id", m.id},
                           {"label", m.label},
                           {"anchors", ids(m.anchors)},
                           {"cohesion", m.cohesion ? Json(*m.cohesion) : Json(nullptr)},
                           {"isHome", m.is_home}});
    LAPILLI_CHECK(modules == expected.at("modules"));
    auto domains = Json::array();
    for (const auto& d : actual.domains)
        domains.push_back(
            {{"name", d.name},
             {"via", d.via == IntegralDomain::Via::Direct ? "direct" : "scene-adjacent"},
             {"anchors", ids(d.anchors)}});
    LAPILLI_CHECK(domains == expected.at("domains"));
    auto scenes = Json::array();
    for (const auto& s : actual.scenes) {
        Json item = {{"id", s.id}};
        if (s.label) item["label"] = *s.label;
        item["domains"] = s.domains;
        if (s.coincides_with_domain) item["coincidesWithDomain"] = *s.coincides_with_domain;
        scenes.push_back(std::move(item));
    }
    LAPILLI_CHECK(scenes == expected.at("scenes"));
    LAPILLI_CHECK_EQ(actual.spec_clauses.size(), expected.at("specClauses").size());
    for (std::size_t i = 0; i < actual.spec_clauses.size(); ++i)
        LAPILLI_CHECK(expected.at("specClauses").at(i).at("id") == actual.spec_clauses.at(i).id);
    LAPILLI_CHECK_EQ(actual.rules.size(), expected.at("rules").size());
    for (std::size_t i = 0; i < actual.rules.size(); ++i)
        LAPILLI_CHECK(expected.at("rules").at(i).at("id") == actual.rules.at(i).id);
}

void check_judge(const IntegralQuery& query, const IntegralResult& result, const Json& fixture) {
    const auto expected = fixture.at("prompt").get<std::string>();
    LAPILLI_CHECK_EQ(assemble_judge_prompt(query, result), expected);
    const auto& replies = fixture.at("replies");
    for (std::size_t index = 0; index < replies.size(); ++index) {
        const auto response = judge_scope(
            query, result, [&](std::string_view prompt) -> Expected<std::string, IntegralError> {
                LAPILLI_CHECK_EQ(prompt, expected);
                return replies.at(index).get<std::string>();
            });
        LAPILLI_CHECK(response);
        const auto& decision = fixture.at("decisions").at(index);
        LAPILLI_CHECK(detail::decision_json(*response) == decision);
        auto replay = detail::read_decision(decision);
        LAPILLI_CHECK(replay && detail::decision_json(*replay) == decision);
        LAPILLI_CHECK(ids(response->keep_anchors) == decision.at("keepAnchors"));
        LAPILLI_CHECK(decision.at("keepDomains") == response->keep_domains);
        LAPILLI_CHECK(decision.at("reason") == response->reason);
        LAPILLI_CHECK(decision.at("confidence") == response->confidence);
        LAPILLI_CHECK(decision.at("answer") ==
                      (response->answer ? Json(*response->answer) : Json(nullptr)));
        const auto scope = decision.at("sufficientScope");
        if (scope == "domain")
            LAPILLI_CHECK(response->sufficient_scope == ScopeDecision::SufficientScope::Domain);
        else
            LAPILLI_CHECK(scope == "scene-adjacent" &&
                          response->sufficient_scope ==
                              ScopeDecision::SufficientScope::SceneAdjacent);
    }
}

template <class T>
const T* borrow(const std::optional<T>& item) {
    return item ? &*item : nullptr;
}
constexpr auto kSnapshots =
    "search, content keys, exact prompts and recorded judge decisions across Node contexts";
LAPILLI_TEST(kSnapshots) {
    for (const std::string name : {"market", "recovery"}) {
        const auto ctx = tests::context::load_context("context/" + name + ".json");
        LAPILLI_CHECK(ctx);
        const IntegralContext input{ctx->graph,         borrow(ctx->domains),
                                    &ctx->functions,    borrow(ctx->spec_clauses),
                                    borrow(ctx->links), borrow(ctx->rules)};
        const auto owner =
            ctx->domains && !ctx->domains->empty() ? ctx->domains->front().domain : "missing";
        const auto scenes = create_scene_model({{"scene-A", "fixture", {owner, "missing"}}});
        std::ifstream file("07/integral-" + name + ".json", std::ios::binary);
        LAPILLI_CHECK(file.is_open());
        const auto data =
            lapilli::json::parse(std::string{std::istreambuf_iterator<char>{file}, {}});
        LAPILLI_CHECK_EQ(data.size(), 5U);
        for (const auto& fixture : data) {
            const auto& expected = fixture.at("result");
            const auto query = query_from(expected.at("query"));
            const auto result = integral_search(input, query, scenes);
            LAPILLI_CHECK(result);
            check_bundle(*result, expected);
            auto bundle = detail::result_json(*result);
            LAPILLI_CHECK(bundle.erase("elapsedMs") == 1);
            LAPILLI_CHECK_EQ(lapilli::json::stringify(bundle), lapilli::json::stringify(expected));
            check_judge(query, *result, fixture);
        }
    }
}
} // namespace
} // namespace anatomia::integral
