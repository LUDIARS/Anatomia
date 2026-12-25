#pragma once

#include "common/expected.hpp"

#include <lapilli/ordered.hpp>

#include <optional>
#include <string>
#include <string_view>

namespace anatomia::fs {

/** Paths are relative to the queried root, slash separated, without trailing separators. */
struct GitIgnoredPaths {
    lapilli::OrderedSet<std::string> dirs;
    lapilli::OrderedSet<std::string> files;
};

enum class GitIgnoreFailureKind { Unavailable, Refused };

// Preserve the reason for falling back to a local ignore scan.
struct GitIgnoreFailure {
    GitIgnoreFailureKind kind;
    std::string message;
};

using GitIgnoreResult = Expected<GitIgnoredPaths, GitIgnoreFailure>;

/** Distinguish an absent Git or work tree from a failed query in a repository. */
[[nodiscard]] GitIgnoreResult query_git_ignored_paths(std::string_view root);

/** nullopt means unknown, distinct from Git reporting an empty set. */
[[nodiscard]] std::optional<GitIgnoredPaths> list_git_ignored_paths(std::string_view root);

} // namespace anatomia::fs
