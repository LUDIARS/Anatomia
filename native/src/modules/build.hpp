// Domain: domain-modeling
#pragma once

#include "common/types.hpp"
#include "modules/types.hpp"

#include <span>
#include <vector>

namespace anatomia::modules {

// Partition functions at the requested structural granularity.
[[nodiscard]] std::vector<ModuleUnit> build_modules(
    std::span<const FunctionNode> functions,
    ModuleGranularity granularity = ModuleGranularity::Dir);
// Index each member anchor by its assigned module.
[[nodiscard]] ModuleIndex module_index(std::span<const ModuleUnit> modules);

} // namespace anatomia::modules
