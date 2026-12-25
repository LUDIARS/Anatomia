#include "graph/override_dispatch.hpp"

#include "graph/detail.hpp"

#include <lapilli/text.hpp>

#include <algorithm>
#include <set>

namespace anatomia::graph {
// Offer the strongest evidence per implementation, excluding recursive base calls.
std::vector<DispatchEvidence> resolve_override_dispatch(const CodeGraph& graph) {
    if (!graph.type_registry) return {};
    const auto& registry = *graph.type_registry;
    std::set<std::string> untyped;
    std::vector<const UnresolvedCall*> abstract_calls;
    if (graph.unresolved)
        for (const auto& drop : *graph.unresolved) {
            if (drop.reason == UnresolvedReason::UnresolvedReceiver)
                untyped.insert(drop.callee_name);
            if (drop.reason == UnresolvedReason::AbstractNoImpl &&
                detail::present(drop.receiver_type))
                abstract_calls.push_back(&drop);
        }
    auto incoming = [&](const AnchorId& id) {
        const auto* edges = graph.reverse_adjacency.get(id);
        return edges && std::ranges::any_of(*edges, [&](const Edge& edge) {
                   return edge.kind == EdgeKind::Calls && edge.from != id;
               });
    };
    lapilli::OrderedMap<AnchorId, DispatchEvidence> best;
    const auto offer = [&](const DispatchEvidence& item) {
        const auto* current = best.get(item.target);
        if (!current || current->via > item.via) best.set(item.target, item);
    };
    for (const auto& [type, method, id] : registry.method_definitions()) {
        const auto bases = registry.overridden_by(type, method);
        if (const auto called = std::ranges::find_if(bases, incoming); called != bases.end()) {
            offer({id, *called, std::nullopt, DispatchVia::BaseCall});
            continue;
        }
        const auto match = std::ranges::find_if(abstract_calls, [&](const UnresolvedCall* drop) {
            return drop->callee_name == method && drop->receiver_type != type &&
                   registry.is_self_or_ancestor(type, *drop->receiver_type);
        });
        if (match != abstract_calls.end()) {
            offer({id, bases.empty() ? std::nullopt : std::optional{bases.front()},
                   (*match)->receiver_type, DispatchVia::AbstractCall});
        } else if (!bases.empty() && untyped.contains(method))
            offer({id, bases.front(), std::nullopt, DispatchVia::UnresolvedCall});
    }
    std::vector<DispatchEvidence> result;
    for (auto& [key, item] : best) result.push_back(std::move(item));
    std::ranges::sort(result, lapilli::text::JsLess{},
                      [](const auto& item) -> const std::string& { return item.target.value; });
    return result;
}
} // namespace anatomia::graph
