// Domain: code-checks
#pragma once

#include "code_checks/types.hpp"

#include <array>
#include <functional>

namespace anatomia::code_checks {

// Reference each family once in the TS evaluation order.
extern const std::array<std::reference_wrapper<const CheckFamily>, 6> check_families;

// Return rule ids and default levels across all families.
[[nodiscard]] RuleSeverities default_severities();

} // namespace anatomia::code_checks
