// Domain: code-checks
#pragma once

#include "code_checks/types.hpp"
#include "common/expected.hpp"
#include "common/types.hpp"

#include <span>
#include <string>
#include <string_view>

namespace anatomia::code_checks {

inline constexpr std::string_view kCodeCheckConfigPath = ".anatomia/code-checks.json";
extern const CodeCheckThresholds default_thresholds;
extern const CodeCheckConfig default_config;

// Validate fields, thresholds, levels and all rule references before applying overrides.
[[nodiscard]] Expected<CodeCheckConfig, CodeCheckDiagnostic> parse_code_check_config(
    const Json& json, std::span<const std::string> known_rules) noexcept;

// An absent file selects defaults. Invalid or unreadable files report diagnostics.
[[nodiscard]] Expected<CodeCheckConfig, CodeCheckDiagnostic> load_code_check_config(
    std::string_view repo_root, std::span<const std::string> known_rules) noexcept;

} // namespace anatomia::code_checks
