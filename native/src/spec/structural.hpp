// Domain: spec-linkage
#pragma once

#include "common/expected.hpp"
#include "common/types.hpp"
#include "spec/error.hpp"

#include <span>
#include <string>
#include <vector>

namespace anatomia::spec {

// Score clause keywords against path components and any readable exported names.
[[nodiscard]] Expected<std::vector<Link>, SpecDiagnostic> find_structural_links(
    std::span<const SpecClause> clauses, std::span<const std::string> code_files) noexcept;

} // namespace anatomia::spec
