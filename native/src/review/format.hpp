// Domain: supply-verify
#pragma once

#include "review/build.hpp"

#include <string>

namespace anatomia::review {

// Render a repository review with its summary and selected findings.
[[nodiscard]] std::string format_review(const ReviewReport& report);

} // namespace anatomia::review
