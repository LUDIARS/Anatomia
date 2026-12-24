// Domain: domain-modeling
#pragma once

#include "domains/program/types.hpp"

#include <span>
#include <vector>

namespace anatomia::domains {

// Classify each module by dependency artifacts, config, framework hints and heuristics in that
// order.
[[nodiscard]] ProgramDomainResult<std::vector<ClassifiedModule>> classify_program_modules(
    std::span<const modules::ModuleUnit> modules, std::span<const ProgramSymbol> symbols,
    const ProgramDomainConfig& config);

} // namespace anatomia::domains
