#pragma once
#include "map/types.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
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
// Remove unavailable roots and select one representative per checkout.
[[nodiscard]] MapResult<NormalizedSources> normalize_map_sources(
    std::span<const MapProjectSource> sources, const LoadBundleOptions& options) noexcept;
} // namespace anatomia::map
