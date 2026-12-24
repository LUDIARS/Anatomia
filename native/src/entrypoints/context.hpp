// Domain: static-anatomy
#pragma once

#include "common/expected.hpp"
#include "common/types.hpp"
#include "entrypoints/types.hpp"

#include <optional>
#include <vector>

namespace anatomia::core {
struct AnalysisContext;
} // namespace anatomia::core

namespace anatomia::entrypoints {

// Obtain the entry graph for this analysis snapshot.
[[nodiscard]] Expected<EntryPointGraph, EntryPointFailure> entry_point_graph_for(
    const core::AnalysisContext& ctx);
// List roots reaching the anchor in order of proximity.
[[nodiscard]] Expected<std::vector<NearestEntry>, EntryPointFailure> nearest_entries_for(
    const core::AnalysisContext& ctx, const std::optional<AnchorId>& anchor, double limit = 3);

} // namespace anatomia::entrypoints
