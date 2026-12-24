// Domain: code-checks
#pragma once

#include "code_checks/types.hpp"

#include <string>

namespace anatomia::code_checks {

// Render the human-readable report including any incomplete parses.
[[nodiscard]] std::string format_code_check_report(const CodeCheckReport& report);

} // namespace anatomia::code_checks
