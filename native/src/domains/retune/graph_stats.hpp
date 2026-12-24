// Domain: domain-modeling
#pragma once

#include "domains/retune/error.hpp"
#include "domains/retune/types.hpp"

#include <span>
#include <vector>

namespace anatomia::core {
struct AnalysisContext;
} // namespace anatomia::core

namespace anatomia::domains::retune {

inline constexpr double kDefaultLargePercentile = 0.7;

// Combine cyclomatic complexity and both edge counts in JavaScript order.
[[nodiscard]] double node_size(double cyclomatic, double fan_in, double fan_out) noexcept;
// Rank graph nodes by descending size with stable tie ordering.
[[nodiscard]] Expected<std::vector<NodeSummary>, RetuneDiagnostic> summarize_nodes(
    const core::AnalysisContext& ctx);
// Return the nearest-rank value, using zero for an empty sample.
[[nodiscard]] double percentile(std::span<const double> values, double fraction);
// Include positive sizes at the threshold in the large group.
[[nodiscard]] SizeSplit classify_by_size(std::span<const NodeSummary> nodes,
                                         double fraction = kDefaultLargePercentile);
// Rank directories by total size and retain representative function names.
[[nodiscard]] std::vector<DirStat> dir_stats(std::span<const NodeSummary> nodes);

} // namespace anatomia::domains::retune
