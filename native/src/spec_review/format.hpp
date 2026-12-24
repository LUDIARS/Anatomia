// Domain: spec-linkage
#pragma once

#include "spec_review/review.hpp"

#include <string>

namespace anatomia::spec_review {

// Format the grade, category counts and ordered findings for the text CLI.
[[nodiscard]] std::string format_spec_review(const SpecReviewReport& report);

} // namespace anatomia::spec_review
