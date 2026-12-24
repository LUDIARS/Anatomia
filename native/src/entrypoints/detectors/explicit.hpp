// Domain: static-anatomy
#pragma once

#include "entrypoints/detectors/types.hpp"

namespace anatomia::entrypoints {

// Apply user-supplied inclusion rules to the indexed symbols.
[[nodiscard]] DetectorResult detect_explicit_config(const DetectorInput& input);
// Resolve explicit entry annotations in the permitted source files.
[[nodiscard]] DetectorResult detect_explicit_annotation(const DetectorInput& input);

} // namespace anatomia::entrypoints
