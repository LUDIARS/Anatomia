#pragma once

#include "integral/types.hpp"

namespace anatomia::integral::detail {
// String(value) for a parsed JSON value.
[[nodiscard]] std::string to_js_string(const Json& value);
// Preserve omitted range fields in both judge input and content hashing.
[[nodiscard]] Json range_json(const IntegralRange& range);
// Return the path the search took to this anchor.
[[nodiscard]] std::string via_name(IntegralAnchor::Via via);
// Match the public termination reason in the prompt and report.
[[nodiscard]] std::string stop_name(IntegralResult::StopReason reason);
} // namespace anatomia::integral::detail
