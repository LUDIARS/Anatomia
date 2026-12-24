// Domain: domain-modeling
#pragma once

#include <string_view>

namespace anatomia::domains {

// Identify dependency artifacts that belong to infrastructure by convention.
[[nodiscard]] bool is_dependency_artifact_path(std::string_view path);

} // namespace anatomia::domains
