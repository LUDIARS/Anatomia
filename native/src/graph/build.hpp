#pragma once

#include "common/types.hpp"
#include "graph/error.hpp"
#include "graph/type_resolve.hpp"

#include <optional>
#include <span>
#include <vector>

namespace anatomia::graph {

// Snapshot of a resolved graph, including both indexes and evidence for omitted edges.
struct CodeGraph {
    using Adjacency = lapilli::OrderedMap<AnchorId, std::vector<Edge>>;

    lapilli::OrderedMap<AnchorId, CodeNode> nodes;
    Adjacency adjacency;
    Adjacency reverse_adjacency;
    std::vector<Edge> edges;
    std::optional<TypeRegistry> type_registry;
    std::optional<std::vector<SourceReferenceEvidence>> reference_evidence;
    std::optional<std::vector<UnresolvedCall>> unresolved;
};

using EdgeInfoMap = lapilli::OrderedMap<AnchorId, FunctionEdgeInfo>;

// Extract call and field facts while the detached body is still available.
[[nodiscard]] std::optional<FunctionEdgeInfo> extract_function_edge_info(const FunctionNode& fn);
// Collect the per-function summaries in file order.
[[nodiscard]] EdgeInfoMap extract_edge_info(std::span<const FileNode> files);
// Resolve edges for all files with optional precomputed edge summaries.
[[nodiscard]] Expected<CodeGraph, GraphError> build_graph(std::span<const FileNode> files,
                                                          const EdgeInfoMap* edge_info = nullptr);
// Overlay a diff without modifying the base graph held in the analysis cache.
[[nodiscard]] Expected<CodeGraph, GraphError> augment_graph(const CodeGraph& base,
                                                            std::span<const FileNode> diff_files,
                                                            const EdgeInfoMap& diff_edge_info);

} // namespace anatomia::graph
