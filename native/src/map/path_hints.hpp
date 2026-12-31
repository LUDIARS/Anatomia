#pragma once
#include "map/types.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::map {
// The concrete paths that a membership pattern stands for: every path that a pattern of literals
// and simple alternations matches, or the prefix of a pattern that claims a whole subtree.
// Any other pattern yields nothing, since a guess would be a wrong ownership claim.
[[nodiscard]] MapResult<std::vector<std::string>> path_hints_from_pattern(
    std::string_view pattern) noexcept;
// The first of those paths.
[[nodiscard]] MapResult<std::optional<std::string>> path_hint_from_pattern(
    std::string_view pattern) noexcept;
// Only repository-relative, normalized paths may later be joined to a repository.
[[nodiscard]] bool is_safe_path_hint(std::string_view path);
} // namespace anatomia::map
