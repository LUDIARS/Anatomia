// Domain: static-anatomy
#pragma once

#include "entrypoints/types.hpp"

namespace anatomia::core {
struct AnalysisContext;
} // namespace anatomia::core
namespace anatomia::knowledge {
struct KnowledgeGraph;
} // namespace anatomia::knowledge

namespace anatomia::entrypoints {

// Optional knowledge is borrowed from the caller for this lookup.
[[nodiscard]] EntryPointColoring build_coloring(const core::AnalysisContext& ctx,
                                                const knowledge::KnowledgeGraph* state = nullptr);

} // namespace anatomia::entrypoints
