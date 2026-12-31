#pragma once
#include "domains/program/types.hpp"
#include "map/project_codes.hpp"
#include "map/types.hpp"

#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::map {
// The repository a map is built from. Without an ontology directory, its committed one is used.
struct MapProjectInput {
    std::string id;
    std::string root_path;
    std::optional<std::string> ontology_dir;
};

// The link roster, the clock and an already computed source key.
struct BuildProjectMapOptions {
    ProjectRoster roster;
    std::function<std::string()> now;
    std::optional<std::string> source_key;
};

// Build every record of one project from its committed declarations. This never analyzes code.
[[nodiscard]] MapResult<ProjectDomainMap> build_project_domain_map(
    const MapProjectInput& project,
    const BuildProjectMapOptions& options = BuildProjectMapOptions{}) noexcept;

// An absent ontology directory means there are no domain declarations.
[[nodiscard]] MapResult<std::string> compute_map_source_key(
    std::string_view repo_path, const std::optional<std::string>& ontology_dir) noexcept;

// The committed ontology directory, or nothing when it is absent or cannot be read.
[[nodiscard]] std::optional<std::string> committed_ontology_dir(std::string_view repo_path);

// The layers whose declared directories contain, or lie below, any of the paths.
[[nodiscard]] MapResult<std::vector<std::string>> layers_for_paths(
    const domains::ProgramDomainConfig& config, std::span<const std::string> paths) noexcept;
} // namespace anatomia::map
