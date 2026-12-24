// Domain: supply-verify
#pragma once

#include "supply/metrics.hpp"

#include <array>
#include <cstddef>
#include <optional>
#include <span>

namespace anatomia::supply {

// Median, upper cutoff and population size for a single metric.
struct MetricThreshold {
    double median = 0;
    double upper = 0;
    std::size_t n = 0;
};

// One slot per key, in kMetricKeys order.
using Thresholds = std::array<MetricThreshold, kMetricKeys.size()>;

// Upper quantile in the unit interval, defaulting to 0.95.
struct DeriveOptions {
    std::optional<double> upper_percentile;
};

// Interpolate a quantile of ascending values, returning zero for an empty sample.
[[nodiscard]] double percentile(std::span<const double> sorted_asc, double quantile);
// Compute cutoffs from the repository's own metric distributions.
[[nodiscard]] Thresholds derive_thresholds(std::span<const NodeMetrics> metrics,
                                           const DeriveOptions& options = DeriveOptions{});
// Test whether a value strictly exceeds its metric's upper cutoff.
[[nodiscard]] bool is_flagged(const Thresholds& thresholds, MetricKey key, double value);

} // namespace anatomia::supply
