// Domain: supply-verify
#pragma once

#include "supply/plan/types.hpp"

#include <string>

namespace anatomia::supply {

// Render the complete plan for Markdown output.
[[nodiscard]] std::string format_plan(const Plan& plan);

} // namespace anatomia::supply
