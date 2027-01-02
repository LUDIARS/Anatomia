#pragma once

#include "supply/gates/types.hpp"

#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace anatomia::supply {

// Compare naming conventions against nearby declarations.
[[nodiscard]] Gate convention_drift_gate();

// Test surface exported by convention_drift.ts as _internal.
namespace detail {
// Word is one lowercase word, which is valid camelCase and valid snake_case.
enum class CaseStyle { Camel, Pascal, Snake, Word, Other };
// Classify identifier casing for the drift comparison.
[[nodiscard]] CaseStyle case_style(std::string_view name);
// Select the most frequent value, breaking ties deterministically.
[[nodiscard]] std::optional<std::string> dominant(std::span<const std::string> values);
// Find a shared trailing word across sibling names.
[[nodiscard]] std::optional<std::string> common_suffix(std::span<const std::string> names);
// Recognize capitalized component names in JSX or TSX files.
[[nodiscard]] bool is_jsx_component(std::string_view name,
                                    std::optional<std::string_view> file_path);
} // namespace detail

} // namespace anatomia::supply
