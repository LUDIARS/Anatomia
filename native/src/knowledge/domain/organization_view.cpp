#include "knowledge/domain/organization_view.hpp"

#include "knowledge/derived.hpp"
#include "knowledge/log_record.hpp"

#include <algorithm>
#include <set>

namespace anatomia::knowledge {
namespace {
using View = DomainOrganizationView;
using Edge = KnowledgeEdgeKind;
using Domain = View::Domain;

std::string label_of(const KnowledgeNode& node, std::string_view key, const std::string& fallback) {
    if (!node.data || !node.data->contains(key) || !node.data->at(key).is_string()) return fallback;
    return node.data->at(key).get<std::string>();
}
Domain summarize(const KnowledgeNode& node, const std::vector<KnowledgeEdge>& edges) {
    Domain domain;
    domain.id = node.id;
    domain.name = label_of(node, "name", node.id);
    domain.purpose = label_of(node, "purpose", "");
    domain.assignable =
        !node.data || !node.data->contains("assignable") || node.data->at("assignable") != false;
    for (const auto& edge : edges) {
        if (edge.kind == Edge::SubdomainOf && edge.to == node.id)
            domain.child_ids.push_back(edge.from);
        if (edge.from != node.id) continue;
        if (edge.kind == Edge::SubdomainOf && !domain.parent_id) domain.parent_id = edge.to;
        if (edge.kind == Edge::DomainOwnsSpec) domain.owned_clause_ids.push_back(edge.to);
        if (edge.kind == Edge::DomainOwnsCode) domain.owned_code_symbol_ids.push_back(edge.to);
    }
    if (!domain.owned_code_symbol_ids.empty())
        domain.implementation_status = Domain::ImplementationStatus::Implemented;
    return domain;
}
} // namespace

DomainOrganizationView build_domain_organization_view(
    const KnowledgeGraph& state, std::span<const AnalyzedCodeSymbol> analyzed) {
    View view;
    view.knowledge_head = state.head;
    std::vector<KnowledgeEdge> edges;
    for (const auto& [id, edge] : state.edges) edges.push_back(edge);
    std::ranges::stable_sort(edges, detail::precedes_id, &KnowledgeEdge::id);
    std::set<std::string> owned;
    for (const auto& edge : edges) {
        if (edge.kind == Edge::DomainOwnsCode) owned.insert(edge.to);
        const auto name = detail::kEdgeRules.at(static_cast<std::size_t>(edge.kind)).name;
        view.typed_edges.push_back({edge.id, std::string{name}, edge.from, edge.to, edge.evidence});
    }
    lapilli::OrderedMap<std::string, View::UnassignedSymbol> missing;
    for (const auto& [id, node] : state.nodes) {
        if (node.kind == KnowledgeNodeKind::Domain) view.domains.push_back(summarize(node, edges));
        if (node.kind == KnowledgeNodeKind::CodeSymbol && !owned.contains(id))
            missing.set(id, {id,
                             {},
                             label_of(node, "qualifiedName", id),
                             node.revision.source_path.value_or(""),
                             node.revision.source_range});
    }
    for (const auto& item : analyzed)
        if (!owned.contains(item.id))
            missing.set(item.id, {item.id, item.anchor_id, item.qualified_name, item.source_path,
                                  item.source_range});
    for (const auto& [id, item] : missing) view.unassigned_code_symbols.push_back(item);
    std::ranges::stable_sort(view.domains, detail::precedes_id, &Domain::id);
    std::ranges::stable_sort(view.unassigned_code_symbols, detail::precedes_id,
                             &View::UnassignedSymbol::id);
    using Finding = View::Finding;
    for (const auto& domain : view.domains)
        if (domain.implementation_status == Domain::ImplementationStatus::Missing)
            view.drift_findings.push_back(
                {Finding::Kind::SpecOnly, domain.id, Finding::Disposition::None});
    for (const auto& item : view.unassigned_code_symbols)
        view.drift_findings.push_back(
            {Finding::Kind::CodeOnly, item.id, Finding::Disposition::GateB});
    return view;
}
} // namespace anatomia::knowledge
