#pragma once

#include "common/types.hpp"
#include "domains/discovery/investigate_orphans.hpp"

namespace anatomia::domains::discovery {

// The records Node exports, with keys in the same order.
[[nodiscard]] Json to_json(const OrphanFunctionLocation& function);
[[nodiscard]] Json to_json(const OrphanFeatureGroup& group);
[[nodiscard]] Json to_json(const OrphanInvestigation& investigation);

} // namespace anatomia::domains::discovery
