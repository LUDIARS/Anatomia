#include "cli/integral_view.hpp"

#include "cli/node_files.hpp"
#include "core/analyze.hpp"
#include "integral/request.hpp"
#include "modules/evaluate.hpp"

#include <lapilli/js_math.hpp>

#include <algorithm>

namespace anatomia::cli {
namespace {
using integral::IntegralDomain;
using integral::IntegralResult;
using lapilli::json::number_to_js_string;

std::string counts_text(const IntegralResult& result) {
    return "  seeds: " + std::to_string(result.seeds.size()) +
           "  anchors: " + std::to_string(result.anchors.size()) +
           "  modules: " + std::to_string(result.modules.size()) +
           "  domains: " + std::to_string(result.domains.size()) +
           "  scenes: " + std::to_string(result.scenes.size());
}

std::string modules_text(const IntegralResult& result) {
    if (result.modules.empty()) return {};
    constexpr std::size_t kMaxModules = 12;
    constexpr double kPercent = 100;
    std::string text = "\n  機能(modules):";
    for (std::size_t i = 0; i < std::min(kMaxModules, result.modules.size()); ++i) {
        const auto& module = result.modules.at(i);
        const auto cohesion =
            module.cohesion
                ? number_to_js_string(lapilli::js_math::js_round(*module.cohesion * kPercent)) + "%"
                : "n/a";
        text += "\n    - " + module.label + " (" + std::to_string(module.anchors.size()) +
                " fn, 凝集 " + cohesion + ")" + (module.is_home ? " [home]" : "");
    }
    return text;
}

std::string domains_text(const IntegralResult& result) {
    std::string text;
    for (const auto& domain : result.domains) {
        text += text.empty() ? "\n  domains: " : ", ";
        text += domain.name;
        text += domain.via == IntegralDomain::Via::Direct ? "[direct]" : "[scene-adjacent]";
    }
    return text;
}

std::string_view scope_text(integral::ScopeDecision::SufficientScope scope) {
    using Scope = integral::ScopeDecision::SufficientScope;
    switch (scope) {
        case Scope::Function: return "function";
        case Scope::Domain: return "domain";
        case Scope::Scene: return "scene";
        case Scope::SceneAdjacent: return "scene-adjacent";
    }
    return {};
}

std::string_view entry_scope(integral::IntegralScope scope) {
    switch (scope) {
        case integral::IntegralScope::Function: return "function";
        case integral::IntegralScope::Domain: return "domain";
        case integral::IntegralScope::Scene: return "scene";
    }
    return {};
}

std::string_view stop_text(IntegralResult::StopReason reason) {
    return reason == IntegralResult::StopReason::MaxNodes ? "maxNodes" : "budgetMs";
}
} // namespace

std::string integral_text(const integral::IntegralReport& report) {
    const auto& result = report.result;
    std::string text = "integral search — entry=" + result.query.entry.ref + " scope=";
    text.append(entry_scope(result.query.entry.scope)).append("\n").append(counts_text(result));
    text += "\n  elapsed " + number_to_js_string(result.elapsed_ms) + "ms";
    if (result.truncated)
        text.append(" (truncated: ").append(stop_text(result.stop_reason)).append(")");
    text += modules_text(result) + domains_text(result);
    if (!report.decision) return text;
    const auto& decision = *report.decision;
    text.append("\n\njudge: sufficientScope=").append(scope_text(decision.sufficient_scope));
    text += " confidence=" + number_to_js_string(decision.confidence);
    if (report.cached) text += " (cached)";
    text += "\n  " + decision.reason;
    if (decision.answer) text += "\n  answer: " + *decision.answer;
    return text;
}

Expected<integral::IntegralReport, Error> search_entry(const core::AnalysisContext& context,
                                                       const std::string& ref,
                                                       const std::optional<std::string>& scope,
                                                       const Json& range,
                                                       integral::RunIntegralOptions options) {
    const auto evaluated = modules::evaluate_modules_from_graph(context.graph, context.functions);
    if (!evaluated) return Unexpected{Error{std::string{modules::to_string(evaluated.error())}}};
    const auto known = integral::scope_from(scope.value_or("function"));
    if (!known) return Unexpected{uncaught("seeds is not iterable", "TypeError")};
    integral::IntegralQuery query;
    query.entry = {ref, *known};
    query.range = integral::read_range(range);
    options.module_eval = &evaluated->evaluation;
    auto report = integral::run_integral(integral::context_of(context), query, options);
    if (!report) return Unexpected{Error{std::string{integral::to_string(report.error())}}};
    return std::move(*report);
}

} // namespace anatomia::cli
