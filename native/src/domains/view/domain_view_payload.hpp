#pragma once

#include "common/expected.hpp"
#include "domains/view/view_graph.hpp"
#include "modules/evaluate.hpp"

#include <cstddef>
#include <span>

namespace anatomia::core {
struct AnalysisContext;
} // namespace anatomia::core

namespace anatomia::domains {

// The panel shows this many misfit rows.
inline constexpr std::size_t kDomainViewMisfitCap = 50;
// The panel's DV_MAX_UNITS has to agree, or its "top N of M" note is wrong.
inline constexpr std::size_t kDomainViewMaxUnits = 60;

// The views, the modules and the feature-unit graph of every domain, in the key order of Node.
// The nodes and edges come from the display graph. A null evaluation is computed here.
[[nodiscard]] Expected<Json, modules::ModuleError> build_domain_view_payload(
    const core::AnalysisContext& ctx, const modules::ModuleEvaluation* evaluation,
    std::span<const UnitGraphNode> nodes, std::span<const UnitGraphEdge> edges);

} // namespace anatomia::domains
