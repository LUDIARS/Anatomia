#pragma once

#include "common/types.hpp"
#include "domains/program/diagnose.hpp"

namespace anatomia::domains {

// The operator report without its graph, in the key order of `anatomia domains program --json`.
[[nodiscard]] Json encode(const ProgramDomainDiagnosis& diagnosis);
// Only the modules that still need a rule, with the coverage totals.
[[nodiscard]] Json encode_unclassified(const ProgramDomainDiagnosis& diagnosis);

} // namespace anatomia::domains
