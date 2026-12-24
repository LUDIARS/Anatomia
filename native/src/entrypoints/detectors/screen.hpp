// Domain: static-anatomy
#pragma once

#include "entrypoints/detectors/types.hpp"

namespace anatomia::entrypoints {

// Prefer a screen's namesake function, falling back to functions in its file.
[[nodiscard]] DetectorResult detect_screen(const DetectorInput& input);

} // namespace anatomia::entrypoints
