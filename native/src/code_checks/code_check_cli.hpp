// Domain: delivery-surface
#pragma once

#include "code_checks/types.hpp"
#include "common/expected.hpp"

#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace anatomia::code_checks {

// The subcommand owns final routing to stdout or stderr.
struct CodeCheckCliResult {
    int exit_code = 0;
    std::string output;
};

// Arguments exclude the subcommand name. An omitted cwd uses the process working directory.
// Usage and configuration errors carry exit code 2 in the normal command result.
[[nodiscard]] Expected<CodeCheckCliResult, CodeCheckDiagnostic> run_code_check_cli(
    std::span<const std::string_view> argv,
    std::optional<std::string_view> cwd = std::nullopt) noexcept;

} // namespace anatomia::code_checks
