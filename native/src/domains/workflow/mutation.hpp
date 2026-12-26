#pragma once
#include "domains/workflow/error.hpp"

#include <functional>
#include <optional>
#include <span>
#include <utility>

namespace anatomia::domains::detail {
using Mutation = std::function<WorkflowResult<std::monostate>()>;
// Preserve the result type and lifetime across a synchronous, guarded operation.
template <class T, class Guard>
WorkflowResult<T> guarded(const std::function<WorkflowResult<T>()>& task, Guard guard) {
    std::optional<T> result;
    const auto status = guard([&]() -> WorkflowResult<std::monostate> {
        auto value = task();
        if (!value) return Unexpected{value.error()};
        result.emplace(std::move(*value));
        return std::monostate{};
    });
    if (!status) return Unexpected{status.error()};
    return std::move(result.value());
}
// Capture the exact bytes first, restoring them only if the mutation fails.
[[nodiscard]] WorkflowResult<std::monostate> rollback_guard(std::span<const std::string> paths,
                                                            const Mutation& task);
// Serialize mutations per normalized repository path.
[[nodiscard]] WorkflowResult<std::monostate> queue_guard(std::string_view repo_root,
                                                         const Mutation& task);
// Convert filesystem exceptions to the workflow error type before releasing the guard.
[[nodiscard]] WorkflowResult<std::monostate> attempt(const Mutation& task);
} // namespace anatomia::domains::detail
