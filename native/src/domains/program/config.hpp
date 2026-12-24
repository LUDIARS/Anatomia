// Domain: domain-modeling
#pragma once

#include "domains/program/types.hpp"

#include <string_view>

namespace anatomia::domains {

// Distinguish an explicit empty declaration from a missing config file.
struct LoadedProgramDomainConfig {
    ProgramDomainConfig config{};
    bool present = false;
};

// Read repository layer rules with defaults for omitted settings.
[[nodiscard]] ProgramDomainResult<ProgramDomainConfig> load_program_domain_config(
    std::string_view repo_path) noexcept;
// Report whether the effective policy came from a file.
[[nodiscard]] ProgramDomainResult<LoadedProgramDomainConfig>
load_program_domain_config_with_presence(std::string_view repo_path) noexcept;

} // namespace anatomia::domains
