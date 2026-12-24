// Domain: supply-verify
#pragma once

#include "supply/gates/types.hpp"

namespace anatomia::supply {

// Check changed functions against the rules supplied with the diff.
[[nodiscard]] Gate rule_conformance_gate();

} // namespace anatomia::supply
