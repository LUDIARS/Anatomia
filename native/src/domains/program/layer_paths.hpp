// Domain: domain-modeling
#pragma once

#include "domains/program/types.hpp"

#include <optional>
#include <string>
#include <string_view>

namespace anatomia::domains {

// Match a layer glob against a path with normalized separators.
[[nodiscard]] ProgramDomainResult<bool> layer_glob_matches(std::string_view glob,
                                                           std::string_view value);
// A valid path may have no owning layer.
[[nodiscard]] ProgramDomainResult<std::optional<std::string>> layer_of_path(
    const ProgramDomainConfig& config, std::string_view path);

} // namespace anatomia::domains
