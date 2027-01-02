#pragma once

#include "knowledge/refactoring_tasks.hpp"

#include <lapilli/process.hpp>

#include <string>

namespace anatomia::web::detail {

// Send proposals to one task service. The endpoint is an absolute HTTP(S) URL.
[[nodiscard]] knowledge::RefactoringTaskSink http_refactoring_task_sink(std::string endpoint);
// Choose the task service from ANATOMIA_REFACTORING_TASK_SINK and the URL variable it names.
[[nodiscard]] knowledge::KnowledgeResult<knowledge::RefactoringTaskSink>
configured_refactoring_task_sink(
    const lapilli::process::EnvList& env = lapilli::process::current_environment());

} // namespace anatomia::web::detail
