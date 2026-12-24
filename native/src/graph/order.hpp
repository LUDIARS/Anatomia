#pragma once

#include <string>
#include <string_view>

namespace anatomia::graph::detail {
// ICU en-US supplies localeCompare order. JS default sorts use lapilli::text::JsLess.
[[nodiscard]] int compare(std::string_view left, std::string_view right);
// Locale-independent Unicode case conversion for substring and prefix queries.
[[nodiscard]] std::string lower(std::string_view text);
} // namespace anatomia::graph::detail
