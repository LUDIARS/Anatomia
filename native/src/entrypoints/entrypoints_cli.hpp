// Domain: static-anatomy
#pragma once

#include "cli/registry.hpp"
#include "entrypoints/types.hpp"

#include <string>
#include <vector>

namespace anatomia::cli {

// Internal helpers for cmd_entrypoints. The command table remains in cli/registry.hpp.
[[nodiscard]] std::vector<std::string> format_entry_point_graph(
    const entrypoints::EntryPointGraph& graph);
// Interpret entrypoints arguments and return the command's output and status.
[[nodiscard]] Result run_entry_points(Arguments args);

} // namespace anatomia::cli
