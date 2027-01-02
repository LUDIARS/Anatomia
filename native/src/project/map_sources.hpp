#pragma once

#include "map/bundle.hpp"
#include "project/manager.hpp"

#include <optional>
#include <string>
#include <vector>

namespace anatomia::project {
// The configured ontology directory while it still exists. A vanished one is a stale pointer: it
// is reported once and ignored, so that the committed directory of the repository applies.
[[nodiscard]] std::optional<std::string> effective_ontology_dir(const Project& project);
// Every registered project as a domain map source, in registry order.
[[nodiscard]] ProjectResult<std::vector<map::MapProjectSource>> map_sources(
    ProjectManager& manager);
} // namespace anatomia::project
