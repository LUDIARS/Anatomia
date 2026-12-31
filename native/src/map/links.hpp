#pragma once
#include "map/project_codes.hpp"
#include "map/types.hpp"

#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::map {
// At most six links per record, to the projects and services that the text itself mentions.
// A project does not link to itself.
[[nodiscard]] MapResult<std::vector<DomainMapLink>> extract_links(
    std::string_view text, std::span<const ProjectCode> roster,
    std::string_view self_project) noexcept;
// "loopback <port>" and "/api/..." routes without duplicates, in first-seen order.
[[nodiscard]] MapResult<std::vector<std::string>> http_surfaces(std::string_view text) noexcept;
} // namespace anatomia::map
