// Domain: code-checks
#pragma once

#include "common/types.hpp"

#include <cstddef>

namespace anatomia::code_checks {

// Count nesting, branches, Boolean sequences and direct recursion.
[[nodiscard]] std::size_t cognitive_complexity(const AstNode& function);

// Count branching paths starting at one for the function itself.
[[nodiscard]] std::size_t cyclomatic_complexity(const AstNode& function);

} // namespace anatomia::code_checks
