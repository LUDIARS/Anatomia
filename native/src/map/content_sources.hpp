#pragma once
#include "map/types.hpp"

#include <string>
#include <string_view>
#include <vector>

namespace anatomia::map {
inline constexpr std::string_view kContentSourcesRel = "spec/domains/content-sources.json";
inline constexpr std::string_view kSpecFeatureRel = "spec/feature";

// The files that participate in source-key invalidation, including matched directory names.
[[nodiscard]] MapResult<std::vector<std::string>> collect_content_source_files(
    std::string_view repo_path) noexcept;
} // namespace anatomia::map
