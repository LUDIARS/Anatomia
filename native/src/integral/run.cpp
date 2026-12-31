#include "integral/run.hpp"

#include "cache/store.hpp"
#include "integral/report_json.hpp"

namespace anatomia::integral {

Expected<IntegralReport, IntegralError> run_integral(const IntegralContext& ctx,
                                                     const IntegralQuery& query,
                                                     const RunIntegralOptions& opts) {
    const SceneModel no_scenes = empty_scene_model();
    auto result =
        integral_search(ctx, query, opts.scenes ? *opts.scenes : no_scenes, opts.module_eval);
    if (!result) return Unexpected{result.error()};
    IntegralReport report{std::move(*result), std::nullopt, false};
    // Phase A is cheap and deterministic. Only the judge call is worth caching.
    if (!opts.llm) return report;

    const auto key = integral_cache_key(assemble_judge_prompt(query, report.result),
                                        opts.fingerprint.value_or("nofp"),
                                        opts.model_id.value_or("default"), kJudgePromptVersion);
    if (!key) return Unexpected{key.error()};
    if (opts.cache) {
        const auto hit = opts.cache->get(*key);
        // The fresh search result reflects the current graph. Replay the judgement alone.
        if (hit && hit->is_object() && hit->contains("decision")) {
            auto decision = detail::read_decision(hit->at("decision"));
            if (!decision) return Unexpected{decision.error()};
            report.decision = std::move(*decision);
            report.cached = true;
            return report;
        }
    }
    auto decision = judge_scope(query, report.result, opts.llm);
    if (!decision) return Unexpected{decision.error()};
    if (opts.cache) {
        const auto saved = opts.cache->set(*key, {{"result", detail::result_json(report.result)},
                                                  {"decision", detail::decision_json(*decision)}});
        if (!saved) return Unexpected{IntegralError::Cache};
    }
    report.decision = std::move(*decision);
    return report;
}

} // namespace anatomia::integral
