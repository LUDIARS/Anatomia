// Domain: supply-verify
#pragma once

#include "review/domain_review.hpp"
#include "review/domain_review_by_layer.hpp"

#include <string>

namespace anatomia::review {

// Render domain coverage and findings for text output.
[[nodiscard]] std::string format_domain_review(const DomainReviewReport& report);
// Render the layer policy and per-layer findings in report order.
[[nodiscard]] std::string format_domain_review_by_layer(const DomainReviewByLayerReport& report);

} // namespace anatomia::review
