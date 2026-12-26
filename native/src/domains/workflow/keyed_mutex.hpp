#pragma once

#include "domains/workflow/mutation.hpp"

#include <functional>
#include <string_view>

namespace anatomia::domains {

// Thread-safety: thread-safe, non-reentrant for one repository. All ontology directories in
// that repository share the same Gate A marker and must use the same queue.
template <class T>
[[nodiscard]] WorkflowResult<T> with_domain_workflow_lock(
    std::string_view repo_root, std::string_view /*ontology_dir*/,
    const std::function<WorkflowResult<T>()>& task) {
    return detail::guarded(task, [&](const detail::Mutation& mutation) {
        return detail::queue_guard(repo_root, mutation);
    });
}

} // namespace anatomia::domains
