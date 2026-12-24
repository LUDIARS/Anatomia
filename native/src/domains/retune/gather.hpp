// Domain: domain-modeling
#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace anatomia::domains::retune {

// Best-effort grounding. Missing or unreadable documents contribute no text.
[[nodiscard]] std::string gather_purpose(std::string_view repo_path);
// Gather headings in feature file order, retaining their title context.
[[nodiscard]] std::vector<std::string> gather_spec_headings(std::string_view repo_path);

} // namespace anatomia::domains::retune
