// Domain: domain-modeling
#pragma once

#include "common/expected.hpp"
#include "common/types.hpp"
#include "modules/types.hpp"

#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace anatomia::graph {
struct CodeGraphQuery;
} // namespace anatomia::graph

namespace anatomia::modules {

enum class ModuleError : std::uint8_t { Nodes, Edges };
// Return a stable diagnostic label for a graph collection failure.
[[nodiscard]] std::string_view to_string(ModuleError error) noexcept;

// Keep the evaluated partition and its index together for graph consumers.
struct GraphModuleEvaluation {
    ModuleEvaluation evaluation;
    ModuleIndex index;
    std::vector<ModuleUnit> modules;
};

// Read the graph's directed edges for module evaluation.
[[nodiscard]] Expected<std::vector<Edge>, ModuleError> collect_edges(
    const graph::CodeGraphQuery& graph);
// Collect graph evidence and evaluate the supplied function population.
[[nodiscard]] Expected<GraphModuleEvaluation, ModuleError> evaluate_modules_from_graph(
    const graph::CodeGraphQuery& graph, std::span<const FunctionNode> functions,
    ModuleGranularity granularity = ModuleGranularity::Dir);

} // namespace anatomia::modules
