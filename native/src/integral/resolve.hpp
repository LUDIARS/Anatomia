// Domain: integral-search
#pragma once

#include "common/expected.hpp"
#include "common/types.hpp"
#include "integral/scene.hpp"
#include "integral/types.hpp"

#include <vector>

namespace anatomia::graph {
struct CodeGraphQuery;
} // namespace anatomia::graph
namespace anatomia::domains {
struct DetectionResult;
} // namespace anatomia::domains

namespace anatomia::integral {

// Borrowed input snapshot. The caller retains all three objects through resolution.
struct ResolveInputs {
    const graph::CodeGraphQuery& graph;
    const std::vector<domains::DetectionResult>& domains;
    const SceneModel& scenes;
};

// Resolve function, domain or scene references to starting anchors.
[[nodiscard]] Expected<std::vector<AnchorId>, IntegralError> resolve_seeds(
    const IntegralQuery::Entry& entry, const ResolveInputs& inputs);

} // namespace anatomia::integral
