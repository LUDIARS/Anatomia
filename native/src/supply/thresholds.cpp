// @spec 閾値 (codebase 相対)
#include "supply/thresholds.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace anatomia::supply {
namespace {
double metric(const NodeMetrics& node, MetricKey key) {
    const auto value = [&] {
        switch (key) {
            case MetricKey::DomainOverlap: return node.domain_overlap;
            case MetricKey::SharedStateFanIn: return node.shared_state_fan_in;
            case MetricKey::CrossDomainDepth: return node.cross_domain_depth;
            case MetricKey::Cyclomatic: return node.cyclomatic;
            case MetricKey::FanIn: return node.fan_in;
            case MetricKey::FanOut: return node.fan_out;
            case MetricKey::Coupling: return node.coupling;
        }
        return std::size_t{0};
    }();
    return static_cast<double>(value);
}
} // namespace

// Linear interpolation between the two nearest ranks (R-7, PERCENTILE.INC).
double percentile(std::span<const double> sorted_asc, double quantile) {
    if (sorted_asc.empty()) return 0;
    if (sorted_asc.size() == 1) return sorted_asc.front();
    if (std::isnan(quantile)) return quantile;
    const auto rank = std::clamp(quantile, 0.0, 1.0) * static_cast<double>(sorted_asc.size() - 1);
    const auto low = std::floor(rank);
    const auto high = std::ceil(rank);
    const auto lower = sorted_asc[static_cast<std::size_t>(low)];
    if (low == high) return lower;
    const auto fraction = rank - low;
    return lower * (1 - fraction) + sorted_asc[static_cast<std::size_t>(high)] * fraction;
}

Thresholds derive_thresholds(std::span<const NodeMetrics> metrics, const DeriveOptions& options) {
    const auto upper = options.upper_percentile.value_or(0.95);
    Thresholds result{};
    std::vector<double> values(metrics.size());
    for (const auto key : kMetricKeys) {
        std::ranges::transform(metrics, values.begin(),
                               [&](const auto& node) { return metric(node, key); });
        std::ranges::sort(values);
        result.at(static_cast<std::size_t>(key)) = {.median = percentile(values, 0.5),
                                                    .upper = percentile(values, upper),
                                                    .n = values.size()};
    }
    return result;
}

bool is_flagged(const Thresholds& thresholds, MetricKey key, double value) {
    return value > thresholds.at(static_cast<std::size_t>(key)).upper;
}
} // namespace anatomia::supply
