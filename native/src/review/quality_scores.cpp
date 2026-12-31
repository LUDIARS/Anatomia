// @spec Code quality from analysis
#include "review/quality_scores.hpp"

#include <lapilli/js_math.hpp>

#include <algorithm>
#include <cstddef>
#include <utility>

namespace anatomia::review {
namespace {
QualityScore ratio(double numerator, double denominator, std::string formula,
                   std::optional<std::string> reason = std::nullopt) {
    QualityScore score{.value = {},
                       .formula = std::move(formula),
                       .numerator = numerator,
                       .denominator = denominator,
                       .unavailable_reason = std::move(reason)};
    if (!score.unavailable_reason && denominator == 0) score.unavailable_reason = "no observations";
    if (!score.unavailable_reason)
        score.value = lapilli::js_math::js_round(10000 * numerator / denominator) / 100;
    return score;
}
} // namespace

QualityScores build_quality_scores(std::span<const supply::NodeMetrics> metrics,
                                   const DomainReviewReport& domains) {
    double calls = 0;
    // The domain review also counts implementors which are not functions. Take the numerator from
    // the same population as the denominator.
    std::size_t assigned = 0;
    std::size_t overlapping = 0;
    for (const auto& metric : metrics) {
        calls += std::max(0.0, static_cast<double>(metric.cyclomatic) - 1);
        assigned += metric.domain_overlap > 0 ? 1U : 0U;
        overlapping += metric.domain_overlap > 1 ? 1U : 0U;
    }
    double internal = 0;
    double boundary = 0;
    for (const auto& entry : domains.domains) {
        internal += static_cast<double>(entry.internal_edges);
        boundary += static_cast<double>(entry.boundary_edges);
    }
    std::optional<std::string> reason;
    if (domains.summary.domains == 0) reason = "no detected domains";
    const auto weighted = 4 * static_cast<double>(metrics.size());
    return {
        .dependency_simplicity =
            ratio(weighted, weighted + calls, "100 / (1 + mean call-out-degree / 4)"),
        .domain_coverage = ratio(static_cast<double>(domains.summary.assigned),
                                 static_cast<double>(domains.summary.functions),
                                 "100 * assigned functions / functions", reason),
        .domain_separation = ratio(static_cast<double>(assigned) - static_cast<double>(overlapping),
                                   static_cast<double>(assigned),
                                   "100 * (assigned - overlapping) / assigned", reason),
        .domain_cohesion = ratio(
            internal, internal + boundary,
            "100 * sum(internal domain edges) / sum(internal + boundary domain edges)", reason)};
}
} // namespace anatomia::review
