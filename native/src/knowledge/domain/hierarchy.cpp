#include "knowledge/domain/hierarchy.hpp"

#include "knowledge/log.hpp"
#include "knowledge/persistence.hpp"

#include <algorithm>

namespace anatomia::knowledge {
// Check the graph before assignments so hierarchy errors take precedence.
KnowledgeStatus validate_domain_hierarchy(std::span<const ApprovedDomain> domains,
                                          std::span<const DomainHierarchyEdge> hierarchy,
                                          std::span<const std::string> assigned_domain_ids) {
    KnowledgeGraph state;
    for (const auto& domain : domains) {
        state.nodes.set(
            domain.id, {domain.id, KnowledgeNodeKind::Domain, domain.aliases, domain.revision, {}});
    }
    for (const auto& edge : hierarchy) {
        const auto id = "subdomain-of:" + edge.child_id + "->" + edge.parent_id;
        state.edges.set(id,
                        {id, KnowledgeEdgeKind::SubdomainOf, edge.child_id, edge.parent_id, {}});
    }
    const auto valid = validate_knowledge_graph(state);
    if (!valid) return valid;
    for (const auto& id : assigned_domain_ids) {
        const auto domain = std::ranges::find(domains, id, &ApprovedDomain::id);
        if (domain == domains.end())
            return detail::knowledge_failure(KnowledgeError::InvalidInput,
                                             "assignment references unknown domain " + id);
        if (!domain->assignable)
            return detail::knowledge_failure(KnowledgeError::InvalidInput,
                                             "aggregate domain " + id + " cannot own code");
    }
    return std::monostate{};
}

// Only present fields replace the approved values, including an explicit false.
KnowledgeResult<ApprovedDomain> edit_domain(const ApprovedDomain& domain,
                                            const DomainPatch& patch) {
    if (patch.id && *patch.id != domain.id)
        return detail::knowledge_failure(KnowledgeError::InvalidInput, "domain id is immutable");
    ApprovedDomain edited = domain;
    if (patch.name) edited.name = *patch.name;
    if (patch.purpose) edited.purpose = *patch.purpose;
    if (patch.responsibilities) edited.responsibilities = *patch.responsibilities;
    if (patch.boundary) edited.boundary = *patch.boundary;
    if (patch.assignable) edited.assignable = *patch.assignable;
    if (patch.ux_critical) edited.ux_critical = *patch.ux_critical;
    if (patch.aliases) edited.aliases = *patch.aliases;
    if (patch.revision) edited.revision = *patch.revision;
    return edited;
}
} // namespace anatomia::knowledge
