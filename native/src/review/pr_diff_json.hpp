#pragma once

#include "review/pr_diff.hpp"

// The report that Revisor reads, in the field order of src/review/pr-diff.ts.
namespace anatomia::review {

[[nodiscard]] Json to_json(const FunctionComplexitySnapshot& snapshot);
[[nodiscard]] Json to_json(const PrComplexitySummary& summary);
[[nodiscard]] Json to_json(const ProgramDomainGate& gate);
[[nodiscard]] Json to_json(const BusinessDomainGate& gate);
[[nodiscard]] Json to_json(const PrDiffReview& review);

} // namespace anatomia::review
