#pragma once
#include "map/types.hpp"

#include <lapilli/json.hpp>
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
// The status and body of the roster response.
struct RosterResponse {
    int status{};
    std::string body;
};
// The Error.name that a failed request has in Node, such as "AbortError" for a timeout.
struct RosterFailure {
    std::string name;
};
inline constexpr std::string_view kProjectCodesPath = "/v1/project-codes";
// Caller-supplied endpoint and transport settings for project codes. An absent environment
// means that of this process.
struct ProjectCodesOptions {
    std::optional<std::string> url;
    std::optional<double> timeout_ms;
    std::function<Expected<RosterResponse, RosterFailure>(std::string_view, double)> fetch_impl;
    std::optional<lapilli::OrderedMap<std::string, std::string>> env;
};
// The roster endpoint of the Concordia service that Excubitor supplies in CONCORDIA_URL.
[[nodiscard]] MapResult<std::optional<std::string>> resolve_project_codes_url(
    const ProjectCodesOptions& options = ProjectCodesOptions{}) noexcept;
// An unavailable service yields an empty roster with the reason, never a failure.
[[nodiscard]] MapResult<ProjectRoster> fetch_project_codes(
    const ProjectCodesOptions& options = ProjectCodesOptions{}) noexcept;
// Accept a bare array or an envelope, and either spelling of the short code.
[[nodiscard]] MapResult<std::vector<ProjectCode>> parse_project_codes(
    const lapilli::Json& payload) noexcept;
// Digest the roster using the Node project-id sort and JSON encoding.
[[nodiscard]] MapResult<std::string> project_codes_key(const ProjectRoster& roster) noexcept;
} // namespace anatomia::map
