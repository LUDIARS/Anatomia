#pragma once
#include "map/types.hpp"

#include <optional>
#include <string>
#include <string_view>

namespace anatomia::map {
// An absent ontology directory means there are no domain declarations.
[[nodiscard]] MapResult<std::string> compute_map_source_key(
    std::string_view repo_path, const std::optional<std::string>& ontology_dir) noexcept;
} // namespace anatomia::map
