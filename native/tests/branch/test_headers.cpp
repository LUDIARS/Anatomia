// Domain: delivery-surface
#include "branch/diff.hpp"
#include "branch/git.hpp"

#include <lapilli/test/check.hpp>

#include <concepts>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace anatomia::branch {

static_assert(requires(const core::AnalysisContext& ctx, std::string_view path,
                       std::string_view ref, const std::vector<std::string>& paths) {
    { is_git_repo(path) } -> std::same_as<BranchResult<bool>>;
    { resolve_repo_roots(path) } -> std::same_as<BranchResult<std::optional<RepoRoots>>>;
    { current_branch(path) } -> std::same_as<BranchResult<std::optional<std::string>>>;
    { head_sha(path) } -> std::same_as<BranchResult<std::optional<std::string>>>;
    { resolve_base(path) } -> std::same_as<BranchResult<std::optional<ResolvedBase>>>;
    { resolve_base(path, ref) } -> std::same_as<BranchResult<std::optional<ResolvedBase>>>;
    { list_branches(path) } -> std::same_as<BranchResult<std::vector<std::string>>>;
    { changed_files(path, ref) } -> std::same_as<BranchResult<std::vector<std::string>>>;
    {
        branch_diff_text(path, ref, paths)
    } -> std::same_as<BranchResult<std::optional<std::string>>>;
    { file_at_ref(path, ref, path) } -> std::same_as<BranchResult<std::optional<std::string>>>;
    { compute_branch_diff(ctx) } -> std::same_as<BranchResult<BranchDiff>>;
});

constexpr auto kBranchMetadata =
    "branch metadata distinguishes unavailable comparisons from detached HEAD";
LAPILLI_TEST(kBranchMetadata) {
    BranchDiff diff;
    diff.reason = "no merge base";
    const BranchResult<BranchDiff> unavailable = diff;
    LAPILLI_CHECK(unavailable && !unavailable->available);
    LAPILLI_CHECK(std::holds_alternative<std::monostate>(unavailable->branch));

    diff.available = true;
    diff.reason.reset();
    diff.branch = nullptr;
    diff.head = std::string{"4321"};
    const auto copy = diff;
    diff.branch = std::string{"topic"};
    LAPILLI_CHECK(std::holds_alternative<std::nullptr_t>(copy.branch));
    LAPILLI_CHECK_EQ(std::get<std::string>(copy.head), "4321");
    LAPILLI_CHECK_EQ(std::get<std::string>(diff.branch), "topic");
    LAPILLI_CHECK_EQ(kDefaultBaseCandidates.front(), "origin/main");
    LAPILLI_CHECK_EQ(kDefaultBaseCandidates.back(), "master");
}

} // namespace anatomia::branch
