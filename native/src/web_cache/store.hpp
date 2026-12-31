#pragma once

#include "web_cache/graph_split.hpp"
#include "web_cache/types.hpp"

#include <optional>
#include <string>
#include <string_view>

namespace anatomia::web_cache {

// The prepared files below a project's cache directory.
[[nodiscard]] std::string web_dir(std::string_view project_cache_dir);

// The identity that every file of one prepare run shares.
struct PrepareStamp {
    std::string project_id;
    std::string fingerprint;
    std::string prepared_at;
};

// Write one envelope per view and then the manifest, which is returned. bundle maps view names to
// their data. The slices are staged and rotated as one directory, so a reader sees either the
// previous run or this one and no group of an earlier run stays behind.
[[nodiscard]] CacheResult<Json> write_web_cache(std::string_view project_cache_dir,
                                                const PrepareStamp& stamp, const Json& bundle,
                                                const GraphSlices* slices = nullptr);

// The readers return nothing for a file that is absent, damaged or of another schema. They answer
// regardless of the current source: the panel shows the last prepared data.
[[nodiscard]] std::optional<Json> read_web_manifest(std::string_view project_cache_dir);
// The whole envelope of a view.
[[nodiscard]] std::optional<Json> read_web_view(std::string_view project_cache_dir,
                                                std::string_view view);
[[nodiscard]] std::optional<Json> read_web_graph_slice(std::string_view project_cache_dir,
                                                       project::GraphViewMode mode,
                                                       std::string_view key);

} // namespace anatomia::web_cache
