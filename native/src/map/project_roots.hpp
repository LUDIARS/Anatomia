#pragma once
#include "map/types.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::map {
struct LoadBundleOptions;
struct MapProjectSource;
enum class DeadRootReason : std::uint8_t { Missing, Emptied };
// Checkout identity and liveness of a registered root.
struct ProjectRootProbe {
    std::optional<DeadRootReason> dead;
    std::string key;
    bool is_main_checkout{};
};
// Indices of surviving sources in registry order and removal diagnostics.
struct NormalizedSources {
    std::vector<std::size_t> positions;
    std::vector<std::string> notes;
};
// Remove unavailable roots and select one representative per checkout. Each distinct outcome is
// also reported once to the console and the log.
[[nodiscard]] MapResult<NormalizedSources> normalize_map_sources(
    std::span<const MapProjectSource> sources, const LoadBundleOptions& options) noexcept;
// Ask the file system and Git about one root. A directory with nothing but the Anatomia cache
// left in it is not a project.
[[nodiscard]] MapResult<ProjectRootProbe> probe_project_root(std::string_view root_path) noexcept;
// True for the "<name>-<12 hex>" id that the registry assigns when a name is taken.
[[nodiscard]] bool is_generated_project_id(std::string_view id) noexcept;
// Forget earlier probes and reports.
void clear_project_root_memo() noexcept;
} // namespace anatomia::map
