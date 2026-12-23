#pragma once

#include <lapilli/json.hpp>

namespace anatomia::cache {
// Enumerate array indices before the remaining keys at each object level.
[[nodiscard]] lapilli::Json ordered_json(const lapilli::Json& input);
} // namespace anatomia::cache
