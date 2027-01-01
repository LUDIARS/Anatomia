#pragma once

#include "web_cache/types.hpp"

#include <string_view>

namespace anatomia::knowledge {
struct KnowledgeGraph;
} // namespace anatomia::knowledge

namespace anatomia::web_cache {

// Derive the links between the two domain layers and store them once per prepare run, as
// web/domain-correspondence.json in canonical form.
[[nodiscard]] CacheResult<knowledge::DomainCorrespondenceQuery> prepare_domain_correspondence(
    std::string_view project_cache_dir, const knowledge::KnowledgeGraph& state);

} // namespace anatomia::web_cache
