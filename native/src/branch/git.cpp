// @spec feature: ブランチ差分解析（branch diff）
#include "branch/git.hpp"

#include "frameworks/scan_text.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/process.hpp>

#include <chrono>
#include <cstddef>

namespace anatomia::branch {
namespace {
namespace text = lapilli::text;
namespace path = frameworks::scan::path;
using Arguments = std::vector<std::string>;

constexpr std::size_t kMaxOutput = 64U << 20;
// Every argv stays under the OS command-length limit, counted like String.length.
constexpr std::size_t kPathspecBudget = 6000;

// Trimmed stdout, or nothing on any failure: a missing directory, a non-zero exit, a signal or
// output beyond the cap all look alike to the callers.
std::optional<std::string> git(std::string_view cwd, const Arguments& args) {
    lapilli::process::Spec spec;
    spec.argv = {"git"};
    spec.argv.insert(spec.argv.end(), args.begin(), args.end());
    spec.cwd = lapilli::fs::from_utf8(cwd);
    spec.timeout = std::chrono::milliseconds{0};
    spec.max_stdout = kMaxOutput;
    spec.max_stderr = kMaxOutput;
    const auto result = lapilli::process::run(spec);
    if (!result.ok()) return std::nullopt;
    auto out = text::sanitize_utf8(result.out);
    if (out.ends_with('\n')) {
        out.pop_back();
        if (out.ends_with('\r')) out.pop_back();
    }
    return out;
}

// split(/\r?\n/)
std::vector<std::string> lines(std::string_view block) {
    auto rows = text::split(block, '\n');
    for (std::size_t i = 0; i + 1 < rows.size(); ++i)
        if (rows.at(i).ends_with('\r')) rows.at(i).pop_back();
    return rows;
}

// Two spellings of one directory compare equal in this form.
std::string forward_slashed(std::string value) {
    std::ranges::replace(value, '\\', '/');
    while (value.ends_with('/')) value.pop_back();
    return value;
}

std::vector<Arguments> chunk_pathspec(std::span<const std::string> paths) {
    std::vector<Arguments> chunks;
    Arguments current;
    std::size_t size = 0;
    for (const auto& item : paths) {
        const auto length = text::js_length(item) + 1;
        if (!current.empty() && size + length > kPathspecBudget) {
            chunks.push_back(std::move(current));
            current.clear();
            size = 0;
        }
        current.push_back(item);
        size += length;
    }
    if (!current.empty()) chunks.push_back(std::move(current));
    return chunks;
}
} // namespace

BranchResult<bool> is_git_repo(std::string_view root_path) {
    return git(root_path, {"rev-parse", "--is-inside-work-tree"}) == "true";
}

BranchResult<std::optional<RepoRoots>> resolve_repo_roots(std::string_view path) {
    using Roots = std::optional<RepoRoots>;
    const auto out =
        git(path, {"rev-parse", "--path-format=absolute", "--show-toplevel", "--git-common-dir"});
    if (!out) return Roots{};
    const auto rows = lines(*out);
    if (rows.size() < 2 || rows.at(0).empty() || rows.at(1).empty()) return Roots{};
    const auto& worktree = rows.at(0);
    // Every linked worktree shares the primary checkout's git directory.
    const auto git_dir = path::resolve(path, rows.at(1));
    if (!git_dir)
        return Unexpected{
            BranchFailure{BranchError::Input, std::string{node_path::to_string(git_dir.error())}}};
    const auto primary = path::basename(*git_dir) == ".git" ? path::dirname(*git_dir) : worktree;
    return Roots{RepoRoots{forward_slashed(worktree), forward_slashed(primary)}};
}

BranchResult<std::optional<std::string>> current_branch(std::string_view root_path) {
    auto out = git(root_path, {"rev-parse", "--abbrev-ref", "HEAD"});
    if (out && (out->empty() || *out == "HEAD")) out.reset();
    return out;
}

BranchResult<std::optional<std::string>> head_sha(std::string_view root_path) {
    return git(root_path, {"rev-parse", "--short", "HEAD"});
}

BranchResult<std::optional<ResolvedBase>> resolve_base(std::string_view root_path,
                                                       std::optional<std::string_view> requested) {
    std::vector<std::string> candidates;
    if (requested && !requested->empty())
        candidates.emplace_back(*requested);
    else
        candidates.assign(kDefaultBaseCandidates.begin(), kDefaultBaseCandidates.end());
    for (const auto& ref : candidates) {
        const auto verified = git(root_path, {"rev-parse", "--verify", "--quiet", ref});
        if (!verified || verified->empty()) continue;
        // The fork point excludes commits that landed on the base afterwards.
        auto base = git(root_path, {"merge-base", ref, "HEAD"});
        if (base && !base->empty()) return std::optional{ResolvedBase{ref, std::move(*base)}};
    }
    return std::optional<ResolvedBase>{};
}

BranchResult<std::vector<std::string>> list_branches(std::string_view root_path) {
    const auto out =
        git(root_path, {"for-each-ref", "--format=%(refname:short)", "refs/heads", "refs/remotes"});
    if (!out || out->empty()) return std::vector<std::string>{};
    const auto current = current_branch(root_path);
    if (!current) return Unexpected{current.error()};
    std::vector<std::string> refs;
    for (const auto& line : lines(*out)) {
        auto ref = text::js_trim(line);
        if (!ref.empty() && !ref.ends_with("/HEAD") && ref != *current)
            refs.push_back(std::move(ref));
    }
    std::vector<std::string> result;
    for (const auto candidate : kDefaultBaseCandidates)
        if (std::ranges::find(refs, candidate) != refs.end()) result.emplace_back(candidate);
    const auto is_known = [](const std::string& ref) {
        return std::ranges::find(kDefaultBaseCandidates, ref) != kDefaultBaseCandidates.end();
    };
    std::erase_if(refs, is_known);
    std::ranges::stable_sort(refs, text::JsLess{});
    result.insert(result.end(), refs.begin(), refs.end());
    return result;
}

BranchResult<std::vector<std::string>> changed_files(std::string_view root_path,
                                                     std::string_view merge_base) {
    const auto tracked =
        git(root_path, {"diff", "--name-only", "--diff-filter=ACMRD", std::string{merge_base}});
    const auto untracked = git(root_path, {"ls-files", "--others", "--exclude-standard"});
    lapilli::OrderedSet<std::string> files;
    for (const auto* block : {&tracked, &untracked}) {
        if (!*block) continue;
        for (const auto& line : lines(**block)) {
            const auto file = text::js_trim(line);
            if (!file.empty()) files.add(file);
        }
    }
    return files.values();
}

BranchResult<std::optional<std::string>> branch_diff_text(std::string_view root_path,
                                                          std::string_view merge_base,
                                                          std::span<const std::string> paths) {
    const Arguments base{"diff", "--no-ext-diff", "--no-textconv", std::string{merge_base}};
    if (paths.empty()) return git(root_path, base);
    std::vector<std::string> parts;
    for (const auto& chunk : chunk_pathspec(paths)) {
        auto args = base;
        args.emplace_back("--");
        args.insert(args.end(), chunk.begin(), chunk.end());
        auto out = git(root_path, args);
        if (out && !out->empty()) parts.push_back(std::move(*out));
    }
    if (parts.empty()) return std::optional<std::string>{};
    return std::optional{text::js_join(parts, "\n")};
}

BranchResult<std::optional<std::string>> file_at_ref(std::string_view root_path,
                                                     std::string_view ref,
                                                     std::string_view rel_path) {
    return git(root_path, {"show", std::string{ref} + ":" + std::string{rel_path}});
}

} // namespace anatomia::branch
