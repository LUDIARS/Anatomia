#pragma once

#include "supply/error.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::knowledge::domain {
struct UxCriticalSurface;
} // namespace anatomia::knowledge::domain

namespace anatomia::supply::plan {

// Repository and detected ownership used to project critical UX surfaces.
struct UxCriticalBridgeInput {
    struct Detection {
        std::string domain;
        std::vector<std::string> implementors;
    };
    std::string repo_path;
    std::string project_id;
    std::optional<std::string> knowledge_write_root;
    std::vector<Detection> detections;
    // Caller owns this optional surface until resolution returns.
    const knowledge::domain::UxCriticalSurface* surface = nullptr;
};

// Locate a project's knowledge log under its configured write root.
[[nodiscard]] std::string knowledge_log_path_for(
    std::string_view repo_path, std::string_view project_id,
    std::optional<std::string_view> knowledge_write_root = std::nullopt);
// Distinguish a missing log from a failure to access it.
[[nodiscard]] SupplyResult<bool> has_knowledge_log(
    std::string_view repo_path, std::string_view project_id,
    std::optional<std::string_view> knowledge_write_root = std::nullopt);
// Map knowledge findings to the domain names used by the analysis.
[[nodiscard]] SupplyResult<std::vector<std::string>> resolve_ux_critical_domain_names(
    const UxCriticalBridgeInput& input);

} // namespace anatomia::supply::plan
