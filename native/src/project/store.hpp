#pragma once

#include "project/registry.hpp"

namespace anatomia::project {
// Explicit settings take precedence over the environment and an existing checkout registry.
[[nodiscard]] ProjectResult<std::string> resolve_home(
    std::optional<std::string_view> home = std::nullopt);
[[nodiscard]] ProjectResult<std::string> registry_path(
    std::optional<std::string_view> home = std::nullopt);
[[nodiscard]] ProjectResult<std::string> cache_root(
    std::optional<std::string_view> home = std::nullopt);
// A missing or unreadable registry is a first run. Do not create directories on read.
[[nodiscard]] ProjectResult<ProjectRegistry> load_registry(
    std::optional<std::string_view> home = std::nullopt);
// Store the v1 registry using the Node field names and two-space indentation.
[[nodiscard]] ProjectResult<std::string> save_registry(
    const ProjectRegistry& registry, std::optional<std::string_view> home = std::nullopt);
} // namespace anatomia::project
