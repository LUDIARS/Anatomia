// Domain: static-anatomy
#pragma once

#include "common/types.hpp"

#include <utility>
#include <vector>

namespace anatomia::dag {

// Classify functions in source order, keeping both versions of changed functions.
struct DiffResult {
    std::vector<FunctionNode> added;
    std::vector<FunctionNode> removed;
    std::vector<std::pair<FunctionNode, FunctionNode>> changed; // before, after
    std::vector<FunctionNode> unchanged;
};

// Match overloads by name and signature, then compare Anchor IDs.
[[nodiscard]] DiffResult diff_files(const FileNode& before, const FileNode& after);

} // namespace anatomia::dag
