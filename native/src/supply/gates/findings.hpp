#pragma once

#include "common/types.hpp"

#include <span>
#include <string>
#include <string_view>
#include <vector>

// Text and anchor lists shared by the gates. Every order is the UTF-16 order of a default JS sort.
namespace anatomia::supply::detail {

// Concatenate the items with a separator between them.
[[nodiscard]] std::string join(std::span<const std::string> items, std::string_view separator);
// Order the items and keep one of each.
[[nodiscard]] std::vector<std::string> unique_strings(std::vector<std::string> items);
// Order the anchors, keeping repetitions.
[[nodiscard]] std::vector<AnchorId> sorted_anchors(std::vector<AnchorId> anchors);
// Order the anchors and keep one of each.
[[nodiscard]] std::vector<AnchorId> unique_anchors(std::vector<AnchorId> anchors);
// One sorted line per finding, repetitions included.
[[nodiscard]] std::string sorted_lines(std::vector<std::string> lines);

} // namespace anatomia::supply::detail
