#pragma once

#include "common/types.hpp"
#include "graph/error.hpp"

#include <span>

namespace anatomia::graph {
// Resolve unique lexical bindings, including relative module aliases and re-exports.
[[nodiscard]] Expected<std::vector<SourceReferenceEvidence>, GraphError> resolve_reference_evidence(
    std::span<const FileNode> files);
} // namespace anatomia::graph
