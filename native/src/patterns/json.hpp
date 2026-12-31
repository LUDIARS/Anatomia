#pragma once

#include "common/types.hpp"
#include "patterns/detect.hpp"

#include <span>
#include <string_view>

namespace anatomia::patterns {

// Public spelling of the access mechanism, such as "service-locator".
[[nodiscard]] std::string_view kind_name(AccessPatternKind kind);
// The AccessPattern[] of src/patterns/detect.ts.
[[nodiscard]] Json patterns_json(std::span<const AccessPattern> patterns);

} // namespace anatomia::patterns
