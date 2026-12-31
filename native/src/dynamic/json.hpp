#pragma once

#include "common/types.hpp"
#include "dynamic/inject_cpp.hpp"
#include "dynamic/viz/active.hpp"
#include "dynamic/viz/timeline.hpp"
#include "dynamic/viz/where.hpp"

#include <span>

namespace anatomia::dynamic {

// The InjectionPatch[] that `trace plan` prints and writes.
[[nodiscard]] Json patches_json(std::span<const InjectionPatch> patches);
// The responses of /api/trace/timeline, /api/trace/active and /api/trace/where.
[[nodiscard]] Json timeline_json(const TimelineData& timeline);
[[nodiscard]] Json overlay_json(const ActiveOverlay& overlay);
[[nodiscard]] Json where_json(const WhereLabel& where);

} // namespace anatomia::dynamic
