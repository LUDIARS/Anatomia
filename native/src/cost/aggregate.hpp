#pragma once

#include "cost/feed.hpp"

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace anatomia::cost {

// Token usage and estimated spending for one bucket of distinct service/session pairs.
struct CostAgg {
    std::string key;
    std::size_t sessions = 0;
    double calls = 0;
    double input_tokens = 0;
    double output_tokens = 0;
    double cache_read_tokens = 0;
    double cache_creation_tokens = 0;
    double cost_usd = 0;
};

// Panel totals, ranked breakdowns and the most recent source timestamp in epoch ms.
struct CostFeedReport {
    CostAgg total{.key = "(total)"};
    std::vector<CostAgg> by_service;
    std::vector<CostAgg> by_model;
    std::optional<double> updated_at;
};

// Fold the latest cumulative summary for each service, session, model and backend.
[[nodiscard]] CostFeedReport aggregate_cost_feed(std::span<const CostFeedEntry> entries);
// Preserve the camelCase field names and key order consumed by the cost panel.
void to_json(lapilli::Json& value, const CostAgg& agg);
// Encode an empty feed with a null updatedAt value for the HTTP response.
void to_json(lapilli::Json& value, const CostFeedReport& report);
} // namespace anatomia::cost
