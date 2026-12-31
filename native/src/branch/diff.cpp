// @spec feature: ブランチ差分解析（branch diff）
#include "branch/diff.hpp"

#include "branch/git.hpp"
#include "core/analyze.hpp"
#include "dag/diff.hpp"
#include "dag/extract.hpp"
#include "dag/hash.hpp"
#include "dag/normalize.hpp"
#include "dag/parser.hpp"
#include "frameworks/scan_text.hpp"
#include "fs/repo_path.hpp"
#include "fs/source_extensions.hpp"
#include "obs/utc.hpp"

#include <lapilli/ordered.hpp>

#include <chrono>
#include <map>
#include <utility>

namespace anatomia::branch {
namespace {
namespace scan = frameworks::scan;
using Files = std::map<std::string, const FileNode*, std::less<>>;

// Declaration files are left out by the full analysis too, so both sides stay in step.
bool is_source_path(std::string_view rel_path) {
    const auto extension = js::to_lower(scan::path::extname(rel_path));
    if (!extension || !fs::analyzed_source_exts().has(*extension)) return false;
    const auto name = lapilli::text::ascii_lower(rel_path);
    return !name.ends_with(".d.ts") && !name.ends_with(".d.mts") && !name.ends_with(".d.cts");
}

BranchDiffFn row(const FunctionNode& fn) {
    BranchDiffFn result{.anchor = {}, .name = fn.name, .line = fn.source_range.start.line};
    if (fn.id) result.anchor = fn.id->value;
    return result;
}

FileNode empty_file(std::string_view path) {
    FileNode file;
    file.path = path;
    return file;
}

// Anchors include the repository-relative path, so both sides must use the analysis root.
BranchResult<FileNode> parse_earlier(const std::string& path, std::string_view source,
                                     std::string_view root) {
    const auto failed = [](BranchError code, std::string message) {
        return Unexpected{BranchFailure{code, std::move(message)}};
    };
    const auto tree = dag::parse(lapilli::text::to_utf16(source), core::lang_for(path));
    if (!tree) return failed(BranchError::Parse, tree.error().message);
    auto file = empty_file(path);
    file.functions = dag::extract_functions(*tree, path);
    const auto relative = fs::to_repo_relative(path, root);
    for (auto& fn : file.functions) {
        if (!fn.body_ast) return failed(BranchError::Parse, fn.name);
        const auto id = dag::assign_anchor_id(fn, dag::normalize(*fn.body_ast), relative);
        if (!id) return failed(BranchError::Analysis, id.error().message);
        // The comparison only reads the identity, name and signature.
        fn.body_ast.reset();
    }
    return file;
}

BranchDiff not_available(std::string reason, std::string generated_at) {
    BranchDiff diff;
    diff.reason = std::move(reason);
    diff.generated_at = std::move(generated_at);
    return diff;
}

// Nothing is returned when the file exists on neither side or no function changed.
BranchResult<std::optional<BranchDiffFile>> compare_file(std::string_view root,
                                                         const std::string& rel_path,
                                                         const std::string& merge_base,
                                                         const Files& analyzed) {
    using Change = std::optional<BranchDiffFile>;
    const auto found = analyzed.find(rel_path);
    const auto* after = found == analyzed.end() ? nullptr : found->second;
    const auto source = file_at_ref(root, merge_base, rel_path);
    if (!source) return Unexpected{source.error()};
    if (!*source && !after) return Change{};

    const auto path = scan::path::join(root, rel_path);
    BranchResult<FileNode> before = empty_file(path);
    if (*source) before = parse_earlier(path, **source, root);
    if (!before) return Unexpected{before.error()};
    const auto delta = dag::diff_files(*before, after ? *after : empty_file(path));

    BranchDiffFile file{.path = rel_path,
                        .status = !*source ? FileChangeStatus::Added
                                  : !after ? FileChangeStatus::Deleted
                                           : FileChangeStatus::Modified,
                        .added = {},
                        .changed = {},
                        .removed = {}};
    for (const auto& fn : delta.added) file.added.push_back(row(fn));
    for (const auto& [old, current] : delta.changed) file.changed.push_back(row(current));
    for (const auto& fn : delta.removed) {
        file.removed.push_back(row(fn));
        file.removed.back().anchor.reset();
    }
    if (file.added.empty() && file.changed.empty() && file.removed.empty()) return Change{};
    return Change{std::move(file)};
}

OptionalNullable<std::string> nullable(const std::optional<std::string>& value) {
    if (value) return *value;
    return nullptr;
}

void summarize(BranchDiff& diff) {
    lapilli::OrderedSet<std::string> added;
    lapilli::OrderedSet<std::string> changed;
    for (const auto& file : diff.files) {
        for (const auto& fn : file.added)
            if (fn.anchor && !fn.anchor->empty()) added.add(*fn.anchor);
        for (const auto& fn : file.changed)
            if (fn.anchor && !fn.anchor->empty()) changed.add(*fn.anchor);
        diff.summary.functions_added += file.added.size();
        diff.summary.functions_changed += file.changed.size();
        diff.summary.functions_removed += file.removed.size();
    }
    diff.summary.files_changed = diff.files.size();
    auto all = added;
    for (const auto& anchor : changed) all.add(anchor);
    diff.anchors = {added.values(), changed.values(), all.values()};
}
} // namespace

std::string iso_now() {
    using namespace std::chrono;
    const auto now = floor<milliseconds>(system_clock::now());
    const auto day = floor<days>(now);
    const hh_mm_ss time{now - day};
    const auto digits = [](auto value, std::size_t width) {
        const auto number = std::to_string(value);
        return std::string(width - number.size(), '0') + number;
    };
    return obs::detail::utc_day(day) + "T" + digits(time.hours().count(), 2) + ":" +
           digits(time.minutes().count(), 2) + ":" + digits(time.seconds().count(), 2) + "." +
           digits(time.subseconds().count(), 3) + "Z";
}

BranchResult<BranchDiff> compute_branch_diff(const core::AnalysisContext& ctx,
                                             const BranchDiffOptions& opts) {
    const auto& root = ctx.repo_path;
    auto generated_at = iso_now();
    const auto inside = is_git_repo(root);
    if (!inside) return Unexpected{inside.error()};
    if (!*inside) return not_available("not a git repository", std::move(generated_at));
    const auto base = resolve_base(root, opts.base);
    if (!base) return Unexpected{base.error()};
    if (!*base)
        return not_available(
            "no base branch found (looked for origin/main, main, origin/master, master)",
            std::move(generated_at));

    const auto branch = current_branch(root);
    if (!branch) return Unexpected{branch.error()};
    const auto head = head_sha(root);
    if (!head) return Unexpected{head.error()};
    const auto changed = changed_files(root, (*base)->merge_base);
    if (!changed) return Unexpected{changed.error()};

    // Unchanged files are never parsed again. The full analysis is the later side.
    Files analyzed;
    for (const auto& file : ctx.files)
        analyzed.insert_or_assign(scan::relative(root, file.path), &file);

    BranchDiff diff;
    diff.available = true;
    diff.base = (*base)->ref;
    diff.merge_base = (*base)->merge_base;
    diff.branch = nullable(*branch);
    diff.head = nullable(*head);
    diff.generated_at = std::move(generated_at);
    for (const auto& rel_path : *changed) {
        if (!is_source_path(rel_path)) continue;
        auto file = compare_file(root, rel_path, (*base)->merge_base, analyzed);
        if (!file) return Unexpected{file.error()};
        if (*file) diff.files.push_back(std::move(**file));
    }
    summarize(diff);
    return diff;
}
} // namespace anatomia::branch
