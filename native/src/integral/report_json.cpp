#include "integral/report_json.hpp"

#include "common/json_records.hpp"
#include "integral/query_json.hpp"

#include <algorithm>
#include <array>
#include <type_traits>

namespace anatomia::integral {
namespace {
constexpr std::array<std::string_view, 4> kScopes{"function", "domain", "scene", "scene-adjacent"};
Json ids(const std::vector<AnchorId>& anchors) {
    auto list = Json::array();
    for (const auto& anchor : anchors) list.push_back(anchor.value);
    return list;
}
Json query_json(const IntegralQuery& q) {
    Json item = {
        {"entry",
         {{"ref", q.entry.ref}, {"scope", kScopes.at(static_cast<std::size_t>(q.entry.scope))}}}};
    if (q.graph && q.graph->source) {
        item["graph"] = *q.graph->source;
    } else if (q.graph) {
        auto graph = Json::object();
        if (q.graph->seed_anchors) graph["seedAnchors"] = ids(*q.graph->seed_anchors);
        if (q.graph->known_domains) graph["knownDomains"] = *q.graph->known_domains;
        if (q.graph->known_scenes) graph["knownScenes"] = *q.graph->known_scenes;
        item["graph"] = std::move(graph);
    }
    if (q.range) item["range"] = detail::range_json(*q.range);
    return item;
}
} // namespace

Json detail::result_json(const IntegralResult& r) {
    auto anchors = Json::array();
    for (const auto& a : r.anchors)
        anchors.push_back({{"id", a.id.value},
                           {"name", a.name},
                           {"file", a.file},
                           {"line", a.line},
                           {"via", via_name(a.via)}});
    auto modules = Json::array();
    for (const auto& m : r.modules)
        modules.push_back({{"id", m.id},
                           {"label", m.label},
                           {"anchors", ids(m.anchors)},
                           {"cohesion", m.cohesion ? Json(*m.cohesion) : Json(nullptr)},
                           {"isHome", m.is_home}});
    auto domains = Json::array();
    for (const auto& d : r.domains)
        domains.push_back(
            {{"name", d.name},
             {"via", d.via == IntegralDomain::Via::Direct ? "direct" : "scene-adjacent"},
             {"anchors", ids(d.anchors)}});
    auto scenes = Json::array();
    for (const auto& s : r.scenes) {
        Json item = {{"id", s.id}};
        if (s.label) item["label"] = *s.label;
        item["domains"] = s.domains;
        if (s.coincides_with_domain) item["coincidesWithDomain"] = *s.coincides_with_domain;
        scenes.push_back(std::move(item));
    }
    auto clauses = Json::array();
    for (const auto& c : r.spec_clauses) clauses.push_back(records::encode(c));
    auto rules = Json::array();
    for (const auto& rule : r.rules)
        rules.push_back({{"id", rule.id},
                         {"scope", rule.scope == RuleScope::Domain ? "domain" : "global"},
                         {"description", rule.description},
                         {"predicate", records::encode(rule.predicate)},
                         {"severity", rule.severity == RuleSeverity::Block ? "block" : "warn"}});
    return {{"query", query_json(r.query)}, {"seeds", ids(r.seeds)},
            {"anchors", anchors},           {"modules", modules},
            {"domains", domains},           {"scenes", scenes},
            {"specClauses", clauses},       {"rules", rules},
            {"truncated", r.truncated},     {"stopReason", stop_name(r.stop_reason)},
            {"elapsedMs", r.elapsed_ms},    {"contentKey", r.content_key}};
}
Json detail::decision_json(const ScopeDecision& d) {
    return {{"sufficientScope", kScopes.at(static_cast<std::size_t>(d.sufficient_scope))},
            {"keepAnchors", ids(d.keep_anchors)},
            {"keepDomains", d.keep_domains},
            {"reason", d.reason},
            {"confidence", d.confidence},
            {"answer", d.answer ? Json(*d.answer) : Json(nullptr)}};
}
Json report_json(const IntegralReport& report) {
    return {{"result", detail::result_json(report.result)},
            {"decision", report.decision ? detail::decision_json(*report.decision) : Json(nullptr)},
            {"cached", report.cached}};
}
Expected<ScopeDecision, IntegralError> detail::read_decision(const Json& value) {
    try {
        const auto scope = value.at("sufficientScope").get<std::string>();
        const auto it = std::ranges::find(kScopes, scope);
        if (it == kScopes.end() || !value.at("keepAnchors").is_array())
            return Unexpected{IntegralError::Decode};
        ScopeDecision out;
        out.sufficient_scope = static_cast<ScopeDecision::SufficientScope>(it - kScopes.begin());
        for (const auto& anchor : value.at("keepAnchors"))
            out.keep_anchors.push_back({anchor.get<std::string>()});
        out.keep_domains = value.at("keepDomains").get<std::vector<std::string>>();
        out.reason = value.at("reason").get<std::string>();
        out.confidence = value.at("confidence").get<double>();
        if (!value.at("answer").is_null()) out.answer = value.at("answer").get<std::string>();
        return out;
    } catch (const Json::exception&) {
        return Unexpected{IntegralError::Decode};
    }
}
} // namespace anatomia::integral
