#pragma once

#include "domains/workflow/mutation.hpp"

#include <functional>
#include <span>
#include <string>

namespace anatomia::domains {

// Restore before-images in reverse order on failure. Preserve operation and restore diagnostics.
template <class T>
[[nodiscard]] WorkflowResult<T> with_file_rollback(
    std::span<const std::string> paths, const std::function<WorkflowResult<T>()>& write) {
    return detail::guarded(write, [&](const detail::Mutation& mutation) {
        return detail::rollback_guard(paths, mutation);
    });
}

} // namespace anatomia::domains
