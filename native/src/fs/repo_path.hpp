#pragma once

#include "common/expected.hpp"

#include <string>
#include <string_view>

namespace anatomia::fs {

/** Convert separators to '/', strip a leading './' and trailing separators. */
[[nodiscard]] std::string normalize_slashes(std::string_view path);

/** Normalize the path and remove a matching root, including Windows roots on POSIX. */
[[nodiscard]] std::string to_repo_relative(std::string_view path, std::string_view repo_root);

/** Restore a root, rejecting absolute identities and parent traversal outside it. */
[[nodiscard]] Expected<std::string, std::string> from_repo_relative(std::string_view rel_path,
                                                                    std::string_view repo_root);

} // namespace anatomia::fs
