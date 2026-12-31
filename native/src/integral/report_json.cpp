#include "integral/report_json.hpp"

#include "integral/query_json.hpp"

#include <algorithm>
#include <array>
#include <type_traits>

namespace anatomia::integral {
namespace {
constexpr std::array<std::string_view, 4> kScopes{"function", "domain", "scene", "scene-adjacent"};
constexpr std::array<std::string_view, 7> kEdges{"calls",      "depends",   "reads",   "writes",
                                                 "implements", "overrides", "includes"};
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
Json filter_json(const NodeFilter& f) {
    constexpr std::array<std::string_view, 5> kKinds{"function", "method", "class", "module",
                                                     "file"};
    auto out = Json::object();
    if (f.kind) out["kind"] = kKinds.at(static_cast<std::size_t>(*f.kind));
    if (f.name_pattern) out["namePattern"] = *f.name_pattern;
    if (f.signature_shape_pattern) out["signatureShapePattern"] = *f.signature_shape_pattern;
    if (f.path_pattern) out["pathPattern"] = *f.path_pattern;
    if (f.tags) out["tags"] = *f.tags;
    return out;
}
Json predicate_json(const Predicate& p) {
    return std::visit(
        [](const auto& item) -> Json {
            using T = std::remove_cvref_t<decltype(item)>;
            if constexpr (std::is_same_v<T, Predicate::EdgeForbidden>) {
                return {{"type", "EdgeForbidden"},
                        {"from", filter_json(item.from)},
                        {"to", filter_json(item.to)},
                        {"kind", kEdges.at(static_cast<std::size_t>(item.kind))}};
            } else if constexpr (std::is_same_v<T, Predicate::TemplatePredicate>) {
                return {{"type", "TemplatePredicate"}, {"templateId", item.template_id}};
            } else if constexpr (std::is_same_v<T, Predicate::Not>) {
                return {{"type", "Not"},
                        {"child", item.child ? predicate_json(*item.child) : Json(nullptr)}};
            } else if constexpr (requires { item.children; }) {
                auto children = Json::array();
                for (const auto& child : item.children) children.push_back(predicate_json(child));
                return {{"type", std::is_same_v<T, Predicate::And> ? "And" : "Or"},
                        {"children", children}};
            } else {
                Json out;
                if constexpr (std::is_same_v<T, Predicate::NoCycle>) {
                    out = {{"type", "NoCycle"}, {"scope", filter_json(item.scope)}};
                } else {
                    out = {
                        {"type", std::is_same_v<T, Predicate::FanInCap> ? "FanInCap" : "FanOutCap"},
                        {"target", filter_json(item.target)},
                        {"max", item.max}};
                }
                if (item.kind) out["kind"] = kEdges.at(static_cast<std::size_t>(*item.kind));
                return out;
            }
        },
        p.value);
}
Json clause_json(const SpecClause& c) {
    constexpr std::array<std::string_view, 6> kKinds{"heading",   "paragraph",  "list-item",
                                                     "table-row", "definition", "code-reference"};
    constexpr std::array<std::string_view, 5> kModes{"must", "must-not", "should", "may",
                                                     "descriptive"};
    Json out = {{"id", c.id}};
    if (c.document_id) out["documentId"] = *c.document_id;
    if (c.explicit_id) out["explicitId"] = *c.explicit_id;
    out["sourceFile"] = c.source_file;
    out["heading"] = c.heading;
    out["text"] = c.text;
    if (c.unit_kind) out["unitKind"] = kKinds.at(static_cast<std::size_t>(*c.unit_kind));
    if (c.structural_address) out["structuralAddress"] = *c.structural_address;
    if (c.source_lines)
        out["sourceLines"] = {{"start", c.source_lines->start}, {"end", c.source_lines->end}};
    if (c.revision_hash) out["revisionHash"] = *c.revision_hash;
    if (c.modality) out["modality"] = kModes.at(static_cast<std::size_t>(*c.modality));
    if (c.domain_refs) out["domainRefs"] = *c.domain_refs;
    if (c.symbol_refs) out["symbolRefs"] = *c.symbol_refs;
    if (c.code_references) out["codeReferences"] = *c.code_references;
    if (c.provenance)
        out["provenance"] = {{"method", SpecClause::Provenance::kMethod},
                             {"sourceRevision", c.provenance->source_revision}};
    out["embedding"] = c.embedding ? Json(*c.embedding) : Json(nullptr);
    return out;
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
    for (const auto& c : r.spec_clauses) clauses.push_back(clause_json(c));
    auto rules = Json::array();
    for (const auto& rule : r.rules)
        rules.push_back({{"id", rule.id},
                         {"scope", rule.scope == RuleScope::Domain ? "domain" : "global"},
                         {"description", rule.description},
                         {"predicate", predicate_json(rule.predicate)},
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
