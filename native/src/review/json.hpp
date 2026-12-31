#pragma once

#include "review/build.hpp"
#include "review/domain_review.hpp"
#include "review/domain_review_by_layer.hpp"

#include <span>
#include <vector>

// Field order of the TypeScript literals in src/review/. The CLI, the HTTP routes, the web cache
// and Revisor read these bytes.
namespace anatomia::review {

[[nodiscard]] Json to_json(const ReviewLocation& location);
[[nodiscard]] Json to_json(std::span<const ReviewLocation> locations);
[[nodiscard]] Json to_json(const ReviewViolation& violation);
[[nodiscard]] Json to_json(const ReviewDup& dup);
[[nodiscard]] Json to_json(const ReviewDomainCoupling& coupling);
[[nodiscard]] Json to_json(const DomainOverlap& overlap);
[[nodiscard]] Json to_json(const BoundaryDriftFinding& finding);
[[nodiscard]] Json to_json(const ReviewReport::Quality& quality);
[[nodiscard]] Json to_json(const ReviewReport::ReferenceEvidence& evidence);
[[nodiscard]] Json to_json(const ReviewReport& report);
[[nodiscard]] Json to_json(const DomainReviewReport& report);
[[nodiscard]] Json to_json(const DomainReviewByLayerReport& report);

// An array of any type with a to_json() overload.
template <class T>
[[nodiscard]] Json json_array(const std::vector<T>& values) {
    auto result = Json::array();
    for (const auto& value : values) result.push_back(to_json(value));
    return result;
}

} // namespace anatomia::review
