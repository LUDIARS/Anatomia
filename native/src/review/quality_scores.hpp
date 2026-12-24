// Domain: supply-verify
#pragma once

#include "review/domain_review.hpp"
#include "supply/metrics.hpp"

#include <optional>
#include <span>
#include <string>

namespace anatomia::review {

// Explain a computed value or its absence with the underlying counts.
struct QualityScore {
    std::optional<double> value;
    std::string formula;
    double numerator = 0;
    double denominator = 0;
    std::optional<std::string> unavailable_reason;
};

// Separate dependency and domain measures for the quality report.
struct QualityScores {
    QualityScore dependency_simplicity;
    QualityScore domain_coverage;
    QualityScore domain_separation;
    QualityScore domain_cohesion;
};

// Derive the reported scores from graph metrics and domain coverage.
[[nodiscard]] QualityScores build_quality_scores(std::span<const supply::NodeMetrics> metrics,
                                                 const DomainReviewReport& domains);

} // namespace anatomia::review
