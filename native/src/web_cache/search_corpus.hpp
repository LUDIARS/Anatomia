#pragma once

#include "modules/types.hpp"
#include "web_cache/types.hpp"

namespace anatomia::core {
struct AnalysisContext;
} // namespace anatomia::core

namespace anatomia::web_cache {

// A flat list of the functions, domains, modules and clauses of a project, prepared once so that
// a query never analyzes the repository.
[[nodiscard]] Json build_search_corpus(const core::AnalysisContext& ctx,
                                       const modules::ModuleEvaluation& evaluation,
                                       const modules::ModuleIndex& index);

} // namespace anatomia::web_cache
