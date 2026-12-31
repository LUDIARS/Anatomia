#pragma once

#include "common/types.hpp"
#include "entrypoints/types.hpp"

namespace anatomia::entrypoints {

// A freshly derived EntryPointGraph in the key order of src/entrypoints/derive.ts. The saved
// knowledge manifest has its own canonical order (knowledge/manifest.hpp).
[[nodiscard]] Json graph_json(const EntryPointGraph& graph);
// The canonical EntryPointManifest with its effective configuration.
[[nodiscard]] Json manifest_json(const EntryPointManifest& manifest);

} // namespace anatomia::entrypoints
