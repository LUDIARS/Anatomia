// Domain: supply-verify
#pragma once

#include "supply/plan/types.hpp"

#include <string>

namespace anatomia::supply {

// Render the plan with OKF metadata for downstream consumers.
[[nodiscard]] std::string format_plan_okf(const Plan& plan);

} // namespace anatomia::supply
