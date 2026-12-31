#pragma once

#include "map/inverted_index.hpp"
#include "map/project_codes.hpp"
#include "map/project_roots.hpp"

#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::map {
// A registered project with an optional ontology and prepared cache directory.
struct MapProjectSource {
    std::string id;
    std::string root_path;
    std::optional<std::string> ontology_dir;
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

// The read-only path takes a pre-fetched roster and prepared project caches.
// CacheMiss distinguishes a required rebuild from a successful zero-hit search.
[[nodiscard]] MapResult<DomainMapBundle> load_domain_map_bundle(
    std::span<const MapProjectSource> sources,
    const LoadBundleOptions& options = LoadBundleOptions{},
    const Tokenizer& tokenize = supply::tokenize_relevance_text) noexcept;
} // namespace anatomia::map
