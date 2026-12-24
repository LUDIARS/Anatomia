// Domain: static-anatomy
#pragma once

#include "graph/query.hpp"

#include <utility>

namespace anatomia::graph {

// Own a completed snapshot and expose the read-only query surface.
class InMemoryCodeGraph final : public CodeGraphQuery {
public:
    InMemoryCodeGraph() = default;
    // Accept the original insertion order of nodes, edges and type information.
    explicit InMemoryCodeGraph(CodeGraph graph) : CodeGraphQuery(std::move(graph)) {}
};

} // namespace anatomia::graph
