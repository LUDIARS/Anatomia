#include "modules/evaluate.hpp"

#include "graph/query.hpp"
#include "modules/build.hpp"
#include "modules/cohesion.hpp"

namespace anatomia::modules {
std::string_view to_string(ModuleError error) noexcept {
    return error == ModuleError::Nodes ? "module nodes" : "module edges";
}

Expected<std::vector<Edge>, ModuleError> collect_edges(const graph::CodeGraphQuery& graph) {
    const auto& data = graph.raw();
    std::vector<Edge> out;
    for (const auto& [id, node] : data.nodes) {
        if (const auto* list = data.adjacency.get(id))
            out.insert(out.end(), list->begin(), list->end());
    }
    return out;
}

Expected<GraphModuleEvaluation, ModuleError> evaluate_modules_from_graph(
    const graph::CodeGraphQuery& graph, std::span<const FunctionNode> functions,
    ModuleGranularity granularity) {
    auto modules = build_modules(functions, granularity);
    auto index = module_index(modules);
    auto edges = collect_edges(graph);
    if (!edges) return Unexpected{edges.error()};
    auto evaluation = evaluate_modules(
        modules, *edges, index,
        [&](const AnchorId& id) {
            const auto* node = graph.get_node(id);
            return node ? node->name : "<unknown>";
        },
        granularity);
    return GraphModuleEvaluation{std::move(evaluation), std::move(index), std::move(modules)};
}
} // namespace anatomia::modules
