// Domain: static-anatomy
#pragma once

#include "common/expected.hpp"
#include "entrypoints/types.hpp"

#include <string>

namespace anatomia::core {
struct AnalysisContext;
} // namespace anatomia::core

namespace anatomia::entrypoints {

// The caller owns all referenced inputs until traversal finishes.
struct DeriveEntryPointGraphInput {
    std::string project_id;
    std::string source_revision;
    const core::AnalysisContext& context;
    const EntryPointManifest& manifest;
    const EntryPointColoring* coloring = nullptr;
};

// Traverse the configured edge kinds from each root and retain path evidence.
[[nodiscard]] Expected<EntryPointGraph, EntryPointFailure> derive_entry_point_graph(
    const DeriveEntryPointGraphInput& input);

} // namespace anatomia::entrypoints
