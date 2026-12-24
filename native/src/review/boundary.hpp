// Domain: supply-verify
#pragma once

#include "common/types.hpp"
#include "review/error.hpp"

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace anatomia::graph {
struct CodeGraphQuery;
} // namespace anatomia::graph

namespace anatomia::domains {
struct DetectionResult;
} // namespace anatomia::domains

namespace anatomia::review {

// Number of votes received by one candidate domain.
struct DriftVote {
    std::string domain;
    std::size_t count = 0;
};

// Current ownership and the alternative suggested by neighboring functions.
struct BoundaryDrift {
    AnchorId anchor;
    std::string domain;
    std::string suggested;
    std::vector<DriftVote> votes;
};

// Optional limit on rounds of label propagation.
struct BoundaryDriftOptions {
    std::optional<double> rounds;
};

// Compare detected membership with ownership suggested by graph neighbors.
[[nodiscard]] ReviewResult<std::vector<BoundaryDrift>> detect_boundary_drift(
    const graph::CodeGraphQuery& graph, std::span<const domains::DetectionResult> detections,
    const BoundaryDriftOptions& opts = BoundaryDriftOptions{});

} // namespace anatomia::review
