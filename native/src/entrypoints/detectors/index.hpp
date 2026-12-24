// Domain: static-anatomy
#pragma once

#include "entrypoints/detectors/types.hpp"

#include <array>

namespace anatomia::entrypoints {

// Config, annotation, then the seven convention detectors, in Node reporting order.
extern const std::array<Detector, 9> detectors;

} // namespace anatomia::entrypoints
