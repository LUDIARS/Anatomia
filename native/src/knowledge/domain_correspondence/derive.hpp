// Domain: domain-modeling
#pragma once

#include "knowledge/domain_correspondence/types.hpp"
#include "knowledge/types.hpp"

namespace anatomia::knowledge {

// Follow approved graph links to derive cross-layer weights and their evidence.
[[nodiscard]] DomainCorrespondenceQuery derive_domain_correspondence(const KnowledgeGraph& state);

} // namespace anatomia::knowledge
