// Domain: static-anatomy
#pragma once

#include "entrypoints/detectors/types.hpp"

namespace anatomia::entrypoints {

// Recognize scheduled job callbacks in the permitted sources.
[[nodiscard]] DetectorResult detect_scheduled(const DetectorInput& input);

} // namespace anatomia::entrypoints
