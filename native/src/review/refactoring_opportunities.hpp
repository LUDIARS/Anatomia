#pragma once

#include "review/domain_review.hpp"
#include "review/location.hpp"

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace anatomia::review {

// An example keeps the fields of the finding it was taken from: the ownership votes of a boundary
// drift or the claiming domains of an overlap. Consumers of the JSON see them.
struct OpportunityLocation : ReviewLocation {
    struct Drift {
        std::string domain;
        std::string suggested;
        std::vector<DriftVote> votes;
    };
    std::optional<Drift> drift;
    std::optional<std::vector<std::string>> domains;
};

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
    std::vector<OpportunityLocation> locations;
};

// Uncapped count alongside the selected opportunities.
struct RefactoringOpportunities {
    std::size_t total = 0;
    std::vector<RefactoringOpportunity> items;
};

// The kind as the report spells it.
[[nodiscard]] std::string to_string(RefactoringOpportunity::Kind kind);
// Extract actionable findings from an existing domain review.
[[nodiscard]] RefactoringOpportunities find_refactoring_opportunities(
    const DomainReviewReport& report, std::size_t limit = 50);

} // namespace anatomia::review
