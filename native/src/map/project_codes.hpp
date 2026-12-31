#pragma once
#include "map/types.hpp"

#include <lapilli/ordered.hpp>

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::map {
// A registered project, its display name and optional short code.
struct ProjectCode {
    std::string id;
    std::string name;
    std::string code;
};
// Result of resolving project codes, including any unavailability reason.
struct ProjectRoster {
    std::vector<ProjectCode> codes;
    std::optional<std::string> error;
};
// Caller-supplied endpoint and transport settings for project codes.
struct ProjectCodesOptions {
    std::optional<std::string> url;
    std::optional<double> timeout_ms;
    std::function<MapResult<std::string>(std::string_view, double)> fetch_impl;
    std::optional<lapilli::OrderedMap<std::string, std::string>> env;
};
// Digest the roster using the Node project-id sort and JSON encoding.
[[nodiscard]] MapResult<std::string> project_codes_key(const ProjectRoster& roster) noexcept;
} // namespace anatomia::map
