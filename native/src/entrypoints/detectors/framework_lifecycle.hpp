// Domain: static-anatomy
#pragma once

#include "entrypoints/detectors/types.hpp"

namespace anatomia::entrypoints {

// Find framework callbacks using their lifecycle phases.
[[nodiscard]] DetectorResult detect_framework_lifecycle(const DetectorInput& input);

} // namespace anatomia::entrypoints
