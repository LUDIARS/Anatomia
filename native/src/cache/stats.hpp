#pragma once
#include "transcript.hpp"

#include <lapilli/ordered.hpp>

#include <span>
#include <string>

namespace anatomia::cache {

struct CostParams;

// Count reads and their outcomes within one group.
struct HitTally {
    double gets = 0;
    double hits = 0;
    double misses = 0;
    double hit_rate = 0;
};

using Tallies = lapilli::OrderedMap<std::string, HitTally>;

// Structural hits contribute to hit rate. Only model hits save model calls.
struct CacheStatsReport {
    HitTally global;
    Tallies by_namespace;
    Tallies by_session;
    double llm_calls = 0;
    LlmUsage tokens;
    double estimated_calls_saved = 0;
    double estimated_tokens_saved = 0;

    // Aggregate typed events and render the same text or JSON as the Node CLI.
    [[nodiscard]] static Expected<std::string, CacheError> format_transcript(
        std::span<const CacheValue> events, const CostParams& params, bool json) noexcept;
};

// Accumulate events in encounter order, then round savings at the mean call size.
[[nodiscard]] CacheStatsReport aggregate(std::span<const CacheEvent> events);
// Match Node report spacing, UTF-16 ordering and percentage rounding.
[[nodiscard]] std::string format_report(const CacheStatsReport& report);
// Return the ordered report fields before attaching the cost estimate.
[[nodiscard]] lapilli::Json report_json(const CacheStatsReport& report);
} // namespace anatomia::cache
