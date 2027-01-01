#pragma once

#include "common/types.hpp"
#include "web_cache/types.hpp"

#include <span>
#include <string>

namespace anatomia::knowledge {
struct KnowledgeGraph;
struct SceneInspection;
} // namespace anatomia::knowledge

namespace anatomia::web_cache {

// The approved business hierarchy. Parsed clauses fill what older log records left out, and the
// files that declare screens decide which domains are UX critical.
[[nodiscard]] BusinessDomainView build_business_domain_view(
    const knowledge::KnowledgeGraph& state,
    const knowledge::DomainCorrespondenceQuery& correspondence,
    const knowledge::SceneInspection& inspection, std::span<const SpecClause> clauses,
    std::span<const std::string> screen_files);

} // namespace anatomia::web_cache
