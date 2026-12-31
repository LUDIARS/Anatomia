#include "integral/agent.hpp"

#include "integral/query_json.hpp"

#include <lapilli/js_math.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <cmath>
#include <set>

namespace anatomia::integral {
namespace {
using Scope = ScopeDecision::SufficientScope;

std::string scope_name(IntegralScope scope) {
    switch (scope) {
        case IntegralScope::Function: return "function";
        case IntegralScope::Domain: return "domain";
        case IntegralScope::Scene: return "scene";
    }
    return {};
}

std::string string_value(const Json& value) {
    if (value.is_string()) return value.get<std::string>();
    if (value.is_object()) return "[object Object]";
    if (value.is_array()) {
        std::vector<std::string> fields;
        for (const auto& item : value) fields.push_back(item.is_null() ? "" : string_value(item));
        return lapilli::text::js_join(fields, ",");
    }
    return lapilli::json::stringify(value);
}
std::vector<std::string> strings(const Json& value) {
    std::vector<std::string> out;
    if (value.is_array()) {
        for (const auto& item : value) out.push_back(string_value(item));
    } else if (value.is_string() &&
               !lapilli::text::js_trim(value.get_ref<const std::string&>()).empty()) {
        out.push_back(value.get<std::string>());
    }
    return out;
}
double confidence(const Json& data) {
    const auto it = data.find("confidence");
    if (it == data.end()) return 0.5;
    if (it->is_null()) return 0;
    if (it->is_boolean()) return it->get<bool>() ? 1 : 0;
    const double score = it->is_number() ? lapilli::json::js_number_value(*it)
                                         : lapilli::js_math::js_to_number(string_value(*it));
    return std::isfinite(score) ? std::clamp(score, 0.0, 1.0) : 0.5;
}
ScopeDecision fallback(std::string_view text, const IntegralResult& result) {
    auto reason = lapilli::text::js_slice(lapilli::text::js_trim(text), 0, 200);
    if (reason.empty()) reason = "no judge response; defaulting to full bundle";
    ScopeDecision decision{Scope::SceneAdjacent, result.seeds, {}, std::move(reason), 0.3, {}};
    for (const auto& domain : result.domains) {
        if (domain.via == IntegralDomain::Via::Direct) decision.keep_domains.push_back(domain.name);
    }
    return decision;
}
ScopeDecision decision_for(Json& reply, const IntegralResult& result, ScopeDecision base) {
    const auto& scope = reply["sufficientScope"];
    if (scope == "function")
        base.sufficient_scope = Scope::Function;
    else if (scope == "domain")
        base.sufficient_scope = Scope::Domain;
    else if (scope == "scene")
        base.sufficient_scope = Scope::Scene;
    std::set<std::string> valid;
    for (const auto& anchor : result.anchors) valid.insert(anchor.id.value);
    std::vector<AnchorId> keep;
    for (const auto& id : strings(reply["keepAnchors"])) {
        if (valid.contains(id)) keep.push_back({id});
    }
    if (!keep.empty()) base.keep_anchors = std::move(keep);
    base.keep_domains = strings(reply["keepDomains"]);
    if (reply["reason"].is_string()) base.reason = reply["reason"].get<std::string>();
    base.confidence = confidence(reply);
    if (reply["answer"].is_string()) {
        const auto answer = reply["answer"].get<std::string>();
        if (!lapilli::text::js_trim(answer).empty()) base.answer = answer;
    }
    return base;
}
} // namespace

std::string assemble_judge_prompt(const IntegralQuery& query, const IntegralResult& result) {
    std::vector<std::string> seeds;
    for (const auto& seed : result.seeds) {
        if (seeds.size() == 12) break;
        seeds.push_back(seed.value);
    }
    std::vector<std::string> lines{
        "You are Anatomia's integral-search scope judge. Decide how much of the supplied",
        "context an engineer must load to work on the entry point — no more, no less.",
        "",
        "① ENTRY (initial look-at point + scope):",
        "  ref=" + query.entry.ref + "  scope=" + scope_name(query.entry.scope),
        "",
        "② RELATED GRAPH INFO (what the deterministic search surfaced):",
        "  seeds (" + std::to_string(result.seeds.size()) +
            "): " + lapilli::text::js_join(seeds, ", "),
        "  domains (" + std::to_string(result.domains.size()) + "):"};
    for (const auto& domain : result.domains) {
        const auto via = domain.via == IntegralDomain::Via::Direct ? "direct" : "scene-adjacent";
        lines.push_back("    - " + domain.name + " [" + via + "] (" +
                        std::to_string(domain.anchors.size()) + " anchors)");
    }
    lines.push_back("  scenes (" + std::to_string(result.scenes.size()) + "):");
    for (const auto& scene : result.scenes) {
        const auto label = scene.label && !scene.label->empty() ? " (" + *scene.label + ")" : "";
        const auto same = scene.coincides_with_domain.value_or("");
        lines.push_back("    - " + scene.id + label + " domains=[" +
                        lapilli::text::js_join(scene.domains, ", ") + "]" +
                        (same.empty() ? "" : " ≈domain:" + same));
    }
    lines.push_back("  surfaced functions (" + std::to_string(result.anchors.size()) +
                    ", by layer):");
    constexpr std::size_t kMaxFunctions = 40;
    for (std::size_t i = 0; i < std::min(kMaxFunctions, result.anchors.size()); ++i) {
        const auto& anchor = result.anchors.at(i);
        lines.push_back("    - " + anchor.name + " [" + detail::via_name(anchor.via) + "] @ " +
                        anchor.file + ":" + std::to_string(anchor.line));
    }
    if (result.anchors.size() > kMaxFunctions)
        lines.push_back("    … and " + std::to_string(result.anchors.size() - kMaxFunctions) +
                        " more");
    lines.push_back("  spec clauses (" + std::to_string(result.spec_clauses.size()) + "):");
    constexpr std::size_t kMaxClauses = 8;
    for (std::size_t i = 0; i < std::min(kMaxClauses, result.spec_clauses.size()); ++i)
        lines.push_back("    - " + result.spec_clauses.at(i).heading);
    lines.insert(
        lines.end(),
        {"", "③ EXPLORATION RANGE:",
         "  " + lapilli::json::stringify(detail::range_json(query.range.value_or(IntegralRange{}))),
         result.truncated
             ? "  (search was truncated: " + detail::stop_name(result.stop_reason) + ")"
             : "",
         "", "Return a JSON object with fields:",
         "  sufficientScope: one of \"function\" | \"domain\" | \"scene\" | \"scene-adjacent\"",
         "  keepAnchors: string[]   (anchor ids essential to the task; subset of the above)",
         "  keepDomains: string[]   (domain names essential to the task)",
         "  reason: string          (one or two sentences)",
         "  confidence: number      (0..1 that the kept scope is sufficient)",
         "  answer: string | null   (a self-contained answer IF the bundle already",
         "                           resolves the task; otherwise null)"});
    return lapilli::text::js_join(lines, "\n");
}

Expected<ScopeDecision, IntegralError> parse_scope_decision(std::string_view text,
                                                            const IntegralResult& result) noexcept {
    try {
        auto decision = fallback(text, result);
        const auto start = text.find('{');
        const auto end = text.rfind('}');
        if (start == std::string_view::npos || end == std::string_view::npos || end <= start)
            return decision;
        auto data = lapilli::json::try_parse(text.substr(start, end - start + 1));
        if (!data || !data->is_object()) return decision;
        return decision_for(*data, result, std::move(decision));
    } catch (...) {
        return Unexpected{IntegralError::Decode};
    }
}
Expected<ScopeDecision, IntegralError> judge_scope(const IntegralQuery& query,
                                                   const IntegralResult& result,
                                                   const ScopeJudge& llm) {
    if (!llm) return Unexpected{IntegralError::Judge};
    const auto response = llm(assemble_judge_prompt(query, result));
    if (!response) return Unexpected{response.error()};
    return parse_scope_decision(*response, result);
}
} // namespace anatomia::integral
