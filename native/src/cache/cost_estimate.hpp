#pragma once
#include "stats.hpp"

#include <optional>
#include <string>

namespace anatomia::cache {

// Provider prices are in USD per million input or output tokens.
struct ModelPricing {
    std::string model = "claude-opus-4-8";
    double input_per_mtok = 5;
    double output_per_mtok = 25;
};

// Fallback call size when the transcript contains no measured usage.
struct AssumedCallSize {
    double input_tokens = 1500;
    double output_tokens = 400;
};

// A single environment snapshot for both estimation and formatting.
struct CostParams {
    ModelPricing pricing;
    AssumedCallSize assumed;
};

// Mean price per lookup with its measured or assumed basis.
struct CallPrice {
    double per_call_usd = 0;
    std::string basis;
};

// The three USD totals apply to one session or the whole transcript.
struct CostEstimate {
    double per_call_usd = 0;
    std::string basis;
    double saved_usd = 0;
    double spent_usd = 0;
    double projected_usd = 0;
};

// Trim model names and accept only finite, nonnegative numeric overrides.
[[nodiscard]] CostParams resolve_cost_params(
    const lapilli::process::EnvList& env = lapilli::process::current_environment());
// Average token costs over all recorded calls, even for a session estimate.
[[nodiscard]] CallPrice per_call_usd(const CacheStatsReport& report, const ModelPricing& pricing,
                                     const AssumedCallSize& assumed);
// Price all hits and misses, including structural cache lookups.
[[nodiscard]] CostEstimate estimate_for_tally(const HitTally& tally, const CallPrice& price);
// A missing session or an empty tally has no estimate.
[[nodiscard]] std::optional<CostEstimate> estimate_cost(
    const CacheStatsReport& report, const std::string& session = std::string{},
    const CostParams& params = resolve_cost_params());
// Render four decimal places and mark assumed amounts with a tilde.
[[nodiscard]] std::string format_cost(const CostEstimate& cost,
                                      const CostParams& params = resolve_cost_params());
// Serialize absent estimates as JSON null.
[[nodiscard]] lapilli::Json cost_json(const std::optional<CostEstimate>& cost);

} // namespace anatomia::cache
