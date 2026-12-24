// Domain: domain-modeling
#pragma once

#include "knowledge/domain/types.hpp"
#include "knowledge/error.hpp"

#include <optional>
#include <span>
#include <string>
#include <vector>

namespace anatomia::knowledge {

// Omitted fields retain their current approved values.
struct DomainPatch {
    std::optional<std::string> id;
    std::optional<std::string> name;
    std::optional<std::string> purpose;
    std::optional<std::vector<std::string>> responsibilities;
    std::optional<DomainBoundary> boundary;
    std::optional<bool> assignable;
    std::optional<bool> ux_critical;
    std::optional<std::vector<std::string>> aliases;
    std::optional<RevisionEvidence> revision;
};

// Check parent relationships and whether assigned domains can own code.
[[nodiscard]] KnowledgeStatus validate_domain_hierarchy(
    std::span<const ApprovedDomain> domains, std::span<const DomainHierarchyEdge> hierarchy,
    std::span<const std::string> assigned_domain_ids = std::span<const std::string>{});
// Apply the selected fields to a copy of the approved definition.
[[nodiscard]] KnowledgeResult<ApprovedDomain> edit_domain(const ApprovedDomain& domain,
                                                          const DomainPatch& patch);

} // namespace anatomia::knowledge
