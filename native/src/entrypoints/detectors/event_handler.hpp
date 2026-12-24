// Domain: static-anatomy
#pragma once

#include "entrypoints/detectors/types.hpp"

namespace anatomia::entrypoints {

// Find callbacks registered by event-listener conventions.
[[nodiscard]] DetectorResult detect_event_handler(const DetectorInput& input);

} // namespace anatomia::entrypoints
