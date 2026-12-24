// Domain: static-anatomy
#pragma once

#include "entrypoints/detectors/types.hpp"

namespace anatomia::entrypoints {

// Find handler symbols registered as command-line commands.
[[nodiscard]] DetectorResult detect_cli_command(const DetectorInput& input);

} // namespace anatomia::entrypoints
