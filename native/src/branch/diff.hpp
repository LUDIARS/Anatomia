#pragma once

#include "branch/error.hpp"
#include "common/types.hpp"

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace anatomia::core {
struct AnalysisContext;
} // namespace anatomia::core

namespace anatomia::branch {

// Location of a function on one side of a comparison, with its anchor when known.
struct BranchDiffFn {
    std::optional<std::string> anchor;
    std::string name;
    std::size_t line = 0;
};

enum class FileChangeStatus { Added, Deleted, Modified };

// Changes grouped by repository path, keeping removals separate from current functions.
struct BranchDiffFile {
    std::string path;
    FileChangeStatus status;
    std::vector<BranchDiffFn> added;
    std::vector<BranchDiffFn> changed;
    std::vector<BranchDiffFn> removed;
};

// The selected base, available evidence and totals for a working tree comparison.
struct BranchDiff {
    struct Anchors {
        std::vector<std::string> added;
        std::vector<std::string> changed;
        std::vector<std::string> all;
    };
    struct Summary {
        std::size_t files_changed = 0;
        std::size_t functions_added = 0;
        std::size_t functions_changed = 0;
        std::size_t functions_removed = 0;
    };

    bool available = false;
    std::optional<std::string> reason;
    std::optional<std::string> base;
    std::optional<std::string> merge_base;
    OptionalNullable<std::string> branch;
    OptionalNullable<std::string> head;
    std::string generated_at;
    std::vector<BranchDiffFile> files;
    Anchors anchors;
    Summary summary;
};

// An explicit base ref overrides the ordered default candidates.
struct BranchDiffOptions {
    std::optional<std::string> base;
};

// The current time as Date.toISOString() prints it.
[[nodiscard]] std::string iso_now();
// An unavailable comparison is a BranchDiff with available=false and a reason.
[[nodiscard]] BranchResult<BranchDiff> compute_branch_diff(
    const core::AnalysisContext& ctx, const BranchDiffOptions& opts = BranchDiffOptions{});

} // namespace anatomia::branch
