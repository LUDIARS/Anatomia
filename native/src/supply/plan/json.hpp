#pragma once

#include "supply/plan/types.hpp"

#include <lapilli/json.hpp>

#include <optional>

namespace anatomia::supply {

// The persisted shape of a plan, in the order of its declaration in types.ts. A stored copy ends
// with the repository it belongs to.
[[nodiscard]] lapilli::Json encode_plan(const Plan& plan);
// Read a stored plan. A shape that verify could not act on, such as a dangling item id, is absent.
[[nodiscard]] std::optional<Plan> decode_plan(const lapilli::Json& value);

} // namespace anatomia::supply
