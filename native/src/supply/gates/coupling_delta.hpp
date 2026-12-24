// Domain: supply-verify
#pragma once

#include "supply/gates/types.hpp"

namespace anatomia::supply {

// Compare dependency metrics with the base graph when available.
[[nodiscard]] Gate coupling_delta_gate();

} // namespace anatomia::supply
