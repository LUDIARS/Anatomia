// Domain: delivery-surface
#pragma once

#include "branch/error.hpp"

#include <array>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::branch {

inline constexpr std::array<std::string_view, 4> kDefaultBaseCandidates{"origin/main", "main",
                                                                        "origin/master", "master"};

// Working tree and primary checkout paths, which may differ for linked worktrees.
struct RepoRoots {
    std::string worktree;
    std::string main;
};

// Chosen ref and its common ancestor with HEAD.
struct ResolvedBase {
    std::string ref;
    std::string merge_base;
};

// A missing worktree, detached HEAD, absent ref or file is ordinary absence.
// Preserve git.ts fallback results for callers that can work outside a repository.
[[nodiscard]] BranchResult<bool> is_git_repo(std::string_view root_path);
// Resolve the checkout pair used for project identity.
[[nodiscard]] BranchResult<std::optional<RepoRoots>> resolve_repo_roots(std::string_view path);
// Return the symbolic branch when HEAD is attached.
[[nodiscard]] BranchResult<std::optional<std::string>> current_branch(std::string_view root_path);
// Read the current commit when the checkout has one.
[[nodiscard]] BranchResult<std::optional<std::string>> head_sha(std::string_view root_path);
// Find a merge base for the requested ref or the first usable default candidate.
[[nodiscard]] BranchResult<std::optional<ResolvedBase>> resolve_base(
    std::string_view root_path, std::optional<std::string_view> requested = std::nullopt);
// Enumerate the refs available for branch selection.
[[nodiscard]] BranchResult<std::vector<std::string>> list_branches(std::string_view root_path);
// Collect repository-relative paths changed since the merge base.
[[nodiscard]] BranchResult<std::vector<std::string>> changed_files(std::string_view root_path,
                                                                   std::string_view merge_base);
// Read the patch for the selected paths relative to the merge base.
[[nodiscard]] BranchResult<std::optional<std::string>> branch_diff_text(
    std::string_view root_path, std::string_view merge_base,
    std::span<const std::string> paths = std::span<const std::string>{});
// Read the earlier source at a ref to compare it with the working tree.
[[nodiscard]] BranchResult<std::optional<std::string>> file_at_ref(std::string_view root_path,
                                                                   std::string_view ref,
                                                                   std::string_view rel_path);

} // namespace anatomia::branch
