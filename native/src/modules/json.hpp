#pragma once

#include "common/types.hpp"
#include "modules/types.hpp"

#include <optional>

namespace anatomia::modules {

// The ModuleEvaluation object of src/modules/types.ts. The panel cache stores it verbatim.
[[nodiscard]] Json evaluation_json(const ModuleEvaluation& evaluation);
// Read a cached evaluation back. A record with another shape is nullopt.
[[nodiscard]] std::optional<ModuleEvaluation> read_evaluation(const Json& value);

} // namespace anatomia::modules
