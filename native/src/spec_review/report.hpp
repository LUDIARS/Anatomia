// @spec AIFormat 準拠 spec 構造レビュー
#pragma once
#include "common/types.hpp"
#include "spec_review/review.hpp"

namespace anatomia::spec_review {
// Name of a criterion in both output formats.
[[nodiscard]] std::string_view kind_name(SpecReviewFinding::Kind kind);
// Build the Node-compatible report in property insertion order.
[[nodiscard]] Json report_json(const SpecReviewReport& report);
} // namespace anatomia::spec_review
