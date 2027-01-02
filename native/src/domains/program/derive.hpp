#pragma once

#include "domains/program/types.hpp"
#include "modules/types.hpp"

#include <lapilli/ordered.hpp>

#include <span>
#include <string>
#include <string_view>

namespace anatomia::domains {

// The caller owns the borrowed module, symbol, configuration and coupling data through
// derivation.
struct ProgramDomainDerivationView {
    std::string_view project_id;
    std::string_view source_revision;
    std::span<const modules::ModuleUnit> modules;
    std::span<const ProgramSymbol> symbols;
    const ProgramDomainConfig& config;
    // Pair keys may contain an embedded NUL.
    const lapilli::OrderedMap<std::string, double>* coupling = nullptr;
};

// Build the program graph and report modules without a layer assignment.
[[nodiscard]] ProgramDomainResult<ProgramDomainGraph> derive_program_domains(
    const ProgramDomainDerivationView& input);

} // namespace anatomia::domains
