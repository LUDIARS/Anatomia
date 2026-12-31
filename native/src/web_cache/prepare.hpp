#pragma once

#include "common/types.hpp"
#include "web_cache/types.hpp"

#include <functional>
#include <mutex>
#include <string>
#include <string_view>

namespace anatomia::project {
class ProjectManager;
} // namespace anatomia::project

namespace anatomia::web_cache {

// Identifies the sources and the entry configuration that a prepared cache was made from.
[[nodiscard]] CacheResult<std::string> source_fingerprint(project::ProjectManager& manager,
                                                          const std::string& project_id);

// Analyze a project, build all views and publish them with the domain locator. The gate guards the
// manager and is held only while the manager is used, so that a server answers from the views of
// the previous run while this one is built. Returns the counts of the written manifest.
[[nodiscard]] CacheResult<Json> prepare_web_cache(
    project::ProjectManager& manager, std::recursive_mutex& gate, const std::string& project_id,
    const std::function<void(std::string_view)>& set_phase);

} // namespace anatomia::web_cache
