// Domain: supply-verify
#pragma once

#include "review/domain_review.hpp"
#include "review/location.hpp"

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace anatomia::review {

// Evidence and suggested action for one class of ownership problem.
struct RefactoringOpportunity {
    enum class Kind {
        LowCohesion,
        IsolatedMembers,
        BoundaryDrift,
        OverlappingOwnership,
        MissingOwnership
    };
    Kind kind;
    std::optional<std::string> domain;
    std::size_t count = 0;
    std::string evidence;
    std::string action;
    std::vector<ReviewLocation> locations;
};

// Uncapped count alongside the selected opportunities.
struct RefactoringOpportunities {
    std::size_t total = 0;
    std::vector<RefactoringOpportunity> items;
};

// Extract actionable findings from an existing domain review.
[[nodiscard]] RefactoringOpportunities find_refactoring_opportunities(
    const DomainReviewReport& report, std::size_t limit = 50);

} // namespace anatomia::review
