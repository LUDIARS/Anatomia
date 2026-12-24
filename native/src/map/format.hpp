#pragma once
#include "map/types.hpp"

#include <span>
#include <string>
#include <string_view>

namespace anatomia::map {
inline constexpr std::string_view kNoHitMessage =
    "索引に無い。新規コンテンツか表記ゆれの可能性があります。";
// Render one result with its paths, related services and score.
[[nodiscard]] MapResult<std::string> hit_line(const DomainMapHit& hit) noexcept;
// Render the ranked list or the zero-hit guidance.
[[nodiscard]] MapResult<std::string> format_search_hits(
    std::string_view query, std::span<const DomainMapHit> hits) noexcept;
// Render a complete project, including declaration diagnostics.
[[nodiscard]] MapResult<std::string> format_project_map(const ProjectDomainMap& project) noexcept;
} // namespace anatomia::map
