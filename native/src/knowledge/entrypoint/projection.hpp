// Domain: domain-modeling
#pragma once

#include "knowledge/entrypoint/types.hpp"
#include "knowledge/error.hpp"

#include <string_view>
#include <vector>

namespace anatomia::knowledge {

// Pair the graph manifest with its generated file content.
struct EntryPointProjection {
    EntryPointGraphManifest manifest;
    std::vector<GeneratedArtifact> artifacts;
};

// Serialize the graph for the specified head as canonical JSON with a trailing newline.
[[nodiscard]] KnowledgeResult<EntryPointProjection> build_entry_point_projection(
    const CanonicalEntryPointGraph& canonical, std::string_view knowledge_head);

} // namespace anatomia::knowledge
