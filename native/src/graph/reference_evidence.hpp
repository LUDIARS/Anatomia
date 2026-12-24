#pragma once

#include "common/types.hpp"

#include <span>

namespace anatomia::graph {
// Resolve unique lexical bindings, including relative module aliases and re-exports.
[[nodiscard]] std::vector<SourceReferenceEvidence> resolve_reference_evidence(
    std::span<const FileNode> files);
} // namespace anatomia::graph
