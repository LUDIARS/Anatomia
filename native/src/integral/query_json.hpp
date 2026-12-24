#pragma once

#include "integral/types.hpp"

namespace anatomia::integral::detail {
// Preserve omitted range fields in both judge input and content hashing.
[[nodiscard]] Json range_json(const IntegralRange& range);
// Return the path the search took to this anchor.
[[nodiscard]] std::string via_name(IntegralAnchor::Via via);
// Match the public termination reason in the prompt and report.
[[nodiscard]] std::string stop_name(IntegralResult::StopReason reason);
} // namespace anatomia::integral::detail
