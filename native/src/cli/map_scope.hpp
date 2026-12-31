#pragma once

#include "cli/registry.hpp"
#include "map/bundle.hpp"

#include <optional>
#include <string>
#include <vector>

namespace anatomia::cli {
// The projects that `map` and `plan` cover: an unregistered checkout named with --repo, the
// registered projects named with --project, or the whole registry.
struct MapScope {
    std::optional<std::string> repo;
    std::vector<std::string> projects;
};
[[nodiscard]] Expected<std::vector<map::MapProjectSource>, Error> resolve_map_sources(
    const MapScope& scope);
// The id of an unregistered checkout, from its resolved directory name.
[[nodiscard]] Expected<std::string, Error> checkout_id(std::string_view resolved_path);
// Number.isSafeInteger(Number(word)). A missing word is NaN.
[[nodiscard]] std::optional<double> safe_integer(const std::optional<std::string>& word);
} // namespace anatomia::cli
