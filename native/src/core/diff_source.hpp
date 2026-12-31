#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Reading a unified diff for the verify path. All results are UTF-8 copies of the input.
namespace anatomia::core::detail {

// The part of a diff that changes one file.
struct DiffSection {
    std::string path;
    std::string diff;
};

// The path of the first file header. A deletion falls back to its pre-image.
[[nodiscard]] std::optional<std::string> diff_target_path(std::string_view diff);
// The path of every file header, without repetitions, in diff order.
[[nodiscard]] std::vector<std::string> diff_target_paths(std::string_view diff);
// One section per changed file. Empty unless the diff has several "diff --git" sections.
[[nodiscard]] std::vector<DiffSection> split_diff_by_file(std::string_view diff);
// The post-image lines of the hunks. Text which is not a diff comes back unchanged.
[[nodiscard]] std::string source_from_diff(std::string_view input);

} // namespace anatomia::core::detail
