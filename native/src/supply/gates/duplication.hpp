#pragma once

#include "supply/gates/types.hpp"

namespace anatomia::supply::gates {

// Check for duplicated behavior using the supplied embedding client.
[[nodiscard]] Gate duplication_gate(DuplicationDeps deps);

} // namespace anatomia::supply::gates
