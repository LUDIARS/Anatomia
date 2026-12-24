// Domain: static-anatomy
#pragma once

#include "entrypoints/detectors/types.hpp"

namespace anatomia::entrypoints {

// Resolve HTTP route registrations to handler symbols.
[[nodiscard]] DetectorResult detect_http_route(const DetectorInput& input);

} // namespace anatomia::entrypoints
