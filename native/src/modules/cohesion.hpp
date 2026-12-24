// Domain: domain-modeling
#pragma once

#include "common/types.hpp"
#include "modules/types.hpp"

#include <functional>
#include <span>
#include <string>
#include <vector>

namespace anatomia::modules {

using NameOf = std::function<std::string(const AnchorId&)>;

// Score internal and outgoing structural edges for each module.
[[nodiscard]] std::vector<ModuleCohesion> module_cohesion(std::span<const ModuleUnit> modules,
                                                          std::span<const Edge> edges,
                                                          const ModuleIndex& index);
// Report a function only when another module wins strictly more ties.
[[nodiscard]] std::vector<MisfitFunction> misfit_functions(std::span<const ModuleUnit> modules,
                                                           std::span<const Edge> edges,
                                                           const ModuleIndex& index,
                                                           const NameOf& name_of);
// Measure partition modularity from structural ties.
[[nodiscard]] double modularity(std::span<const ModuleUnit> modules, std::span<const Edge> edges,
                                const ModuleIndex& index);
// Evaluate a partition without reassigning its functions.
[[nodiscard]] ModuleEvaluation evaluate_modules(std::span<const ModuleUnit> modules,
                                                std::span<const Edge> edges,
                                                const ModuleIndex& index, const NameOf& name_of,
                                                ModuleGranularity granularity);

} // namespace anatomia::modules
