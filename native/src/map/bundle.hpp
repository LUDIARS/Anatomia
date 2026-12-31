#pragma once

#include "map/inverted_index.hpp"
#include "map/project_codes.hpp"
#include "map/project_roots.hpp"
#include "map/sources.hpp"

#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::map {
// A registered project with the cache directory of its prepared artifacts, if any.
struct MapProjectSource : MapProjectInput {
    std::optional<std::string> cache_dir;
};

// The cross-project index, its ordered inputs and project diagnostics.
struct DomainMapBundle {
    DomainMapIndex index;
    std::vector<ProjectDomainMap> maps;
    std::vector<std::string> notes;
};

// Bundle settings shared by map callers and supply plan hints.
struct LoadBundleOptions {
    std::function<ProjectRootProbe(std::string_view)> probe;
    std::function<double()> now_ms;
    std::optional<double> probe_cache_ms;
    std::optional<bool> refresh;
    std::optional<ProjectRoster> roster;
    std::optional<ProjectCodesOptions> project_codes;
    std::optional<double> roster_cache_ms;
    std::optional<double> source_check_interval_ms;
    std::function<std::string()> now;
};

// A stale artifact is a miss. The caller must never search it as current data.
[[nodiscard]] MapResult<std::optional<ProjectDomainMap>> read_prepared(
    const MapProjectSource& source, std::string_view source_key,
    std::string_view roster_key) noexcept;

// One project's map. While its sources and the roster are unchanged, reuse the process memo or
// the prepared artifact. Unless refresh is set, a warm map is not rechecked for 30 seconds.
[[nodiscard]] MapResult<ProjectDomainMap> load_project_domain_map(
    const MapProjectSource& source,
    const LoadBundleOptions& options = LoadBundleOptions{}) noexcept;

// Every surviving project in registry order, folded into one index.
[[nodiscard]] MapResult<DomainMapBundle> load_domain_map_bundle(
    std::span<const MapProjectSource> sources,
    const LoadBundleOptions& options = LoadBundleOptions{},
    const Tokenizer& tokenize = supply::tokenize_relevance_text) noexcept;

// Forget the maps, the roster and the root probes of this process.
void clear_domain_map_memo() noexcept;
} // namespace anatomia::map
