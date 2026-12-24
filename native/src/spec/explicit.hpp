// Domain: spec-linkage
#pragma once

#include "common/expected.hpp"
#include "common/types.hpp"
#include "spec/error.hpp"

#include <span>
#include <string>
#include <vector>

namespace anatomia::spec {

// Resolve both source annotations and spec-side file references, including unreadable sources.
[[nodiscard]] Expected<std::vector<Link>, SpecDiagnostic> find_explicit_links(
    std::span<const SpecClause> clauses, std::span<const std::string> code_files) noexcept;

} // namespace anatomia::spec
