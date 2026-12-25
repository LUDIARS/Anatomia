#include "cost_estimate.hpp"

#include <lapilli/js_math.hpp>
#include <lapilli/text.hpp>

#include <cmath>

namespace anatomia::cache {

CostParams resolve_cost_params(const lapilli::process::EnvList& env) {
    CostParams params;
    const auto value = [&](std::string_view key) {
        return lapilli::text::js_trim(lapilli::process::env_get(env, key).value_or(""));
    };
    const auto load = [&](std::string_view key, double& field) {
        const auto text = value(key);
        if (text.empty()) return;
        const auto number = lapilli::js_math::js_to_number(text);
        if (std::isfinite(number) && number >= 0) field = number;
    };
    const auto model = value("ANATOMIA_COST_MODEL");
    if (!model.empty()) params.pricing.model = model;
    load("ANATOMIA_COST_INPUT_PER_MTOK", params.pricing.input_per_mtok);
    load("ANATOMIA_COST_OUTPUT_PER_MTOK", params.pricing.output_per_mtok);
    load("ANATOMIA_COST_CALL_INPUT_TOKENS", params.assumed.input_tokens);
    load("ANATOMIA_COST_CALL_OUTPUT_TOKENS", params.assumed.output_tokens);
    return params;
}

CallPrice per_call_usd(const CacheStatsReport& report, const ModelPricing& pricing,
                       const AssumedCallSize& assumed) {
    const bool measured = report.llm_calls > 0;
    const double input =
        measured ? report.tokens.input_tokens / report.llm_calls : assumed.input_tokens;
    const double output =
        measured ? report.tokens.output_tokens / report.llm_calls : assumed.output_tokens;
    return {.per_call_usd = input / 1'000'000 * pricing.input_per_mtok +
                            output / 1'000'000 * pricing.output_per_mtok,
            .basis = measured ? "measured" : "assumed"};
}

CostEstimate estimate_for_tally(const HitTally& tally, const CallPrice& price) {
    return {.per_call_usd = price.per_call_usd,
            .basis = price.basis,
            .saved_usd = tally.hits * price.per_call_usd,
            .spent_usd = tally.misses * price.per_call_usd,
            .projected_usd = tally.gets * price.per_call_usd};
}

std::optional<CostEstimate> estimate_cost(const CacheStatsReport& report,
                                          const std::string& session, const CostParams& params) {
    const auto* tally = session.empty() ? &report.global : report.by_session.get(session);
    if (!tally || tally->gets == 0) return std::nullopt;
    return estimate_for_tally(*tally, per_call_usd(report, params.pricing, params.assumed));
}

std::string format_cost(const CostEstimate& cost, const CostParams& params) {
    const auto usd = [&](double value) {
        return (cost.basis == "assumed" ? "~$" : "$") + lapilli::js_math::js_to_fixed(value, 4);
    };
    return "estimated cost (" + params.pricing.model + ", " + cost.basis + "):\n" +
           "  saved by cache:     " + usd(cost.saved_usd) + "  (hits avoided)\n" +
           "  spent (misses):     " + usd(cost.spent_usd) + "\n" +
           "  without cache:      " + usd(cost.projected_usd);
}

lapilli::Json cost_json(const std::optional<CostEstimate>& cost) {
    if (!cost) return nullptr;
    return {{"perCallUsd", cost->per_call_usd},
            {"basis", cost->basis},
            {"savedUsd", cost->saved_usd},
            {"spentUsd", cost->spent_usd},
            {"projectedUsd", cost->projected_usd}};
}
} // namespace anatomia::cache
