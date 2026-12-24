#include "log_record.hpp"
#include "persistence.hpp"

#include <map>
#include <set>

namespace anatomia::knowledge {
namespace {
using Kind = KnowledgeEdgeKind;
using Relations = lapilli::OrderedMap<std::string, std::string>;

KnowledgeStatus check_endpoints(const KnowledgeGraph& state) {
    for (const auto& [id, edge] : state.edges) {
        const auto* from = state.nodes.get(edge.from);
        const auto* to = state.nodes.get(edge.to);
        if (!from || !to)
            return detail::knowledge_failure(KnowledgeError::InvalidGraph,
                                             "dangling edge " + edge.id);
        const auto index = static_cast<std::size_t>(edge.kind);
        const auto& rules = detail::kEdgeRules;
        if (index >= rules.size() || from->kind != rules[index].from ||
            to->kind != rules[index].to) {
            return detail::knowledge_failure(KnowledgeError::InvalidGraph,
                                             "edge " + edge.id + " has invalid endpoint kinds");
        }
    }
    return std::monostate{};
}

KnowledgeStatus check_cycles(const Relations& parents, std::string_view kind) {
    std::set<std::string> done;
    for (const auto& entry : parents) {
        std::set<std::string> seen;
        const auto* current = &entry.first;
        while (current && !done.contains(*current)) {
            if (!seen.insert(*current).second) {
                return detail::knowledge_failure(KnowledgeError::InvalidGraph,
                                                 std::string{kind} + " cycle includes " + *current);
            }
            current = parents.get(*current);
        }
        done.merge(seen);
    }
    return std::monostate{};
}

// Each hierarchy has one parent per child. Semantic ownership reverses that direction.
KnowledgeStatus check_cardinality(const KnowledgeEdge& edge, Relations& relation) {
    if (edge.kind == Kind::SubdomainOf || edge.kind == Kind::SubsceneOf) {
        const auto* previous = relation.get(edge.from);
        if (previous && !previous->empty() && *previous != edge.to) {
            const auto kind = detail::kEdgeRules.at(static_cast<std::size_t>(edge.kind)).name;
            return detail::knowledge_failure(
                KnowledgeError::InvalidGraph,
                edge.from + " has multiple " + std::string{kind} + " parents");
        }
        relation.set(edge.from, edge.to);
    }
    if (edge.kind == Kind::DomainOwnsSpec || edge.kind == Kind::DomainOwnsCode) {
        const auto* previous = relation.get(edge.to);
        if (previous && !previous->empty() && *previous != edge.from) {
            return detail::knowledge_failure(KnowledgeError::InvalidGraph,
                                             edge.to + " has multiple semantic owners");
        }
        relation.set(edge.to, edge.from);
    }
    return std::monostate{};
}

void replace_derived(KnowledgeGraph& state, const ReplaceDerivedSet& set) {
    // Snapshot keys before erase. OrderedMap invalidates iterators, unlike a JS Map.
    for (const auto& id : state.nodes.keys()) {
        const auto& data = state.nodes.get(id)->data;
        if (data && data->contains("derivedOwner") && data->at("derivedOwner") == set.owner)
            state.nodes.erase(id);
    }
    for (const auto& id : state.edges.keys()) {
        const auto& evidence = state.edges.get(id)->evidence;
        if (evidence && evidence->contains("derivedOwner") &&
            evidence->at("derivedOwner") == set.owner)
            state.edges.erase(id);
    }
    for (auto node : set.nodes) {
        if (!node.data) node.data = Json::object();
        (*node.data)["derivedOwner"] = set.owner;
        state.nodes.set(node.id, node);
    }
    for (auto edge : set.edges) {
        if (!edge.evidence) edge.evidence = Json::object();
        (*edge.evidence)["derivedOwner"] = set.owner;
        state.edges.set(edge.id, edge);
    }
}

} // namespace

KnowledgeStatus validate_knowledge_graph(const KnowledgeGraph& state) {
    // Preserve Node's error precedence: all endpoints, then cardinality, then each forest.
    auto status = check_endpoints(state);
    if (!status) return status;
    std::map<Kind, Relations> relations;
    for (const auto& entry : state.edges) {
        const auto& edge = entry.second;
        status = check_cardinality(edge, relations[edge.kind]);
        if (!status) return status;
    }
    status = check_cycles(relations[Kind::SubdomainOf], "subdomain-of");
    if (!status) return status;
    return check_cycles(relations[Kind::SubsceneOf], "subscene-of");
}

KnowledgeStatus detail::apply_transaction(KnowledgeGraph& graph,
                                          const KnowledgeTransaction& transaction) {
    for (const auto& op : transaction.operations) {
        if (const auto* node = std::get_if<UpsertNode>(&op))
            graph.nodes.set(node->record.id, node->record);
        else if (const auto* edge = std::get_if<UpsertEdge>(&op))
            graph.edges.set(edge->record.id, edge->record);
        else if (const auto* removed_node = std::get_if<RemoveNode>(&op))
            graph.nodes.erase(removed_node->id);
        else if (const auto* removed_edge = std::get_if<RemoveEdge>(&op))
            graph.edges.erase(removed_edge->id);
        else
            replace_derived(graph, std::get<ReplaceDerivedSet>(op));
    }
    return validate_knowledge_graph(graph);
}
} // namespace anatomia::knowledge
