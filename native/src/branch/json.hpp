#pragma once

#include "branch/diff.hpp"

namespace anatomia::branch {

// Field order of the BranchDiff literal in src/branch/diff.ts. The HTTP route, pr-review and
// Revisor read these bytes.
[[nodiscard]] Json to_json(const BranchDiff& diff);

} // namespace anatomia::branch
