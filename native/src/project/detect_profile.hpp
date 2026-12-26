#pragma once
#include "common/expected.hpp"
#include "project/profile.hpp"

#include <span>
#include <string>
#include <string_view>

namespace anatomia::project {
// Determine the view from all profile sources, including languages without a parser.
[[nodiscard]] GraphViewMode default_graph_view_for_paths(std::span<const std::string> paths);
// Walk parents to find both Unity markers at the same level.
[[nodiscard]] Expected<ProjectKind, std::string> detect_project_kind(std::string_view repo_path);
// Resolve language and framework choices before applying an analysis scope.
[[nodiscard]] Expected<ProjectProfile, std::string> build_project_profile(
    std::string_view repo_path, std::span<const std::string> source_paths);
} // namespace anatomia::project
