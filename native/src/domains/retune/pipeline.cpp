#include "domains/retune/pipeline.hpp"

#include <lapilli/js_math.hpp>
#include <lapilli/json.hpp>

#include <algorithm>
#include <cstddef>

namespace anatomia::domains::retune {

// Keep all low-cohesion findings but limit the drift sample, retaining its full count.
std::vector<std::string> review_feedback_notes(const DomainReviewSummary& review) {
    constexpr double kLowCohesion = 0.5;
    std::vector<std::string> notes;
    for (const auto& domain : review.domains) {
        if (domain.cohesion && domain.cohesion.value() < kLowCohesion) {
            notes.push_back("  - " + domain.domain + " (cohesion " +
                            lapilli::js_math::js_to_fixed(*domain.cohesion, 2) + ", internal " +
                            std::to_string(domain.internal_edges) + " / boundary " +
                            std::to_string(domain.boundary_edges) + ")");
        }
    }
    if (!notes.empty()) {
        notes.insert(notes.begin(), "低凝集ドメイン " + std::to_string(notes.size()) +
                                        " 件 (cohesion < " +
                                        lapilli::json::number_to_js_string(kLowCohesion) + "):");
    }
    if (!review.boundary_drift.empty()) {
        constexpr std::size_t kSampleLimit = 20;
        notes.push_back("境界ズレ疑い " + std::to_string(review.boundary_drift.size()) +
                        " 件（先頭 " + std::to_string(kSampleLimit) + "）:");
        const auto limit = std::min(kSampleLimit, review.boundary_drift.size());
        for (std::size_t i = 0; i < limit; ++i) {
            const auto& finding = review.boundary_drift[i];
            notes.push_back("  - " + finding.name + " (" + finding.file + ":" +
                            std::to_string(finding.line) + ") " + finding.domain + " → " +
                            finding.suggested);
        }
    }
    return notes;
}

} // namespace anatomia::domains::retune
