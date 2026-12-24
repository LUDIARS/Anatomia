#include "entrypoints/coloring.hpp"

#include "core/analyze.hpp"
#include "frameworks/scan_text.hpp"
#include "knowledge/types.hpp"

#include <map>

namespace anatomia::entrypoints {
namespace {
void assign(lapilli::OrderedMap<AnchorId, std::string>& target, const AnchorId& anchor,
            const std::string& id) {
    const auto* prior = target.get(anchor);
    if (!prior || lapilli::text::js_compare(id, *prior) < 0) target.set(anchor, id);
}

void read_state(const knowledge::KnowledgeGraph& state, EntryPointColoring& out) {
    std::map<std::string, AnchorId> anchors;
    for (const auto& [key, node] : state.nodes) {
        if (node.kind != knowledge::KnowledgeNodeKind::CodeSymbol || !node.data) continue;
        const auto found = node.data->find("anchorId");
        if (found != node.data->end() && found->is_string())
            anchors[node.id] = {found->get<std::string>()};
    }
    std::vector<const knowledge::KnowledgeEdge*> edges;
    for (const auto& [key, edge] : state.edges) edges.push_back(&edge);
    std::stable_sort(edges.begin(), edges.end(), [](const auto* a, const auto* b) {
        return frameworks::scan::compare(a->id, b->id) < 0;
    });
    for (const auto* edge : edges) {
        const auto it = anchors.find(edge->to);
        if (it == anchors.end() || it->second.value.empty()) continue;
        if (edge->kind == knowledge::KnowledgeEdgeKind::DomainOwnsCode)
            assign(out.owner, it->second, edge->from);
        if (edge->kind == knowledge::KnowledgeEdgeKind::ProgramDomainContainsCode)
            assign(out.program_domain, it->second, edge->from);
    }
}
} // namespace

EntryPointColoring build_coloring(const core::AnalysisContext& ctx,
                                  const knowledge::KnowledgeGraph* state) {
    EntryPointColoring out;
    if (state) read_state(*state, out);
    if (out.owner.empty() && ctx.domains) {
        for (const auto& d : *ctx.domains) {
            if (d.role == domains::DomainRole::Policy) continue;
            for (const auto& anchor : d.implementors) assign(out.owner, anchor, d.domain);
        }
    }
    return out;
}
} // namespace anatomia::entrypoints
