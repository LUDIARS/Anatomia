// @spec C++ code-level static checks
#pragma once
#include "code_checks/types.hpp"

namespace anatomia::code_checks {
// Render the v1 JSON with the original insertion order of optional evidence.
[[nodiscard]] Json report_json(const CodeCheckReport& report);
} // namespace anatomia::code_checks
