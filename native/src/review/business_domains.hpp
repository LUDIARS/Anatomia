#pragma once

#include "domains/authoring/types.hpp"
#include "review/error.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::review {

// The value of ANATOMIA_PLUGIN_DIR. An empty value still counts as an operator's choice.
[[nodiscard]] std::optional<std::string> operator_domains_dir();
// Load the definitions that the operator chose, else those that the repository commits. Only the
// discovered ones may hold documents that are no domain definitions.
[[nodiscard]] ReviewResult<std::vector<domains::EditableDomainDef>> load_business_domains(
    std::string_view repo_path, const std::optional<std::string>& operator_dir);

} // namespace anatomia::review
