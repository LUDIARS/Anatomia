// Domain: domain-modeling
#pragma once

#include "domains/workflow/error.hpp"

#include <functional>
#include <span>
#include <string>

namespace anatomia::domains {

// Restore before-images in reverse order on failure. Preserve operation and restore diagnostics.
template <class T>
[[nodiscard]] WorkflowResult<T> with_file_rollback(std::span<const std::string> paths,
                                                   const std::function<WorkflowResult<T>()>& write);

} // namespace anatomia::domains
