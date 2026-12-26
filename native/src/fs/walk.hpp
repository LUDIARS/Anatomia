#pragma once

#include "fs/source_extensions.hpp"

#include <lapilli/ordered.hpp>

#include <filesystem>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::fs {

using DirectorySet = lapilli::OrderedSet<std::string>;
using IgnorePredicate = std::function<bool(std::string_view relative_path, bool is_directory)>;
using WarningSink = std::function<void(std::string_view message)>;

/** Built-in names skipped before descending into a directory. */
[[nodiscard]] const DirectorySet& exclude_dirs();

// Track supported bare directory names separately from skipped patterns.
struct GitignoreDirScan {
    DirectorySet dirs;
    std::vector<std::string> skipped;
};

/** The fallback accepts bare names only. Preserve unhandled rules in file order. */
[[nodiscard]] GitignoreDirScan scan_gitignore_dirs(std::string_view root);

/** Detect a separate checkout in this listing, keeping submodules and unreadable markers. */
[[nodiscard]] bool is_nested_working_tree(
    std::string_view path, std::span<const std::filesystem::directory_entry> entries);

/** Iterative, pruning walk. Predicates see slash-separated paths relative to the walk root. */
[[nodiscard]] std::vector<std::string> collect_files_by_ext(
    std::string_view dir, const ExtensionSet& exts, const DirectorySet& excluded = exclude_dirs(),
    const IgnorePredicate& is_ignored = IgnorePredicate{});

// Pair directory pruning with the optional Git path predicate.
struct IgnorePolicy {
    DirectorySet exclude_dirs;
    IgnorePredicate is_ignored;
};

/** Use Git when available, reporting a refused or lossy fallback once through warn. */
[[nodiscard]] IgnorePolicy build_ignore_policy(std::string_view root, const WarningSink& warn);

/** Project-wide source discovery, including the shared exclusion policy. */
[[nodiscard]] std::vector<std::string> collect_project_files(std::string_view root,
                                                             const ExtensionSet& exts,
                                                             const WarningSink& warn);

} // namespace anatomia::fs
