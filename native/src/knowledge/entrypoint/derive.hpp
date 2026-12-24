// Domain: domain-modeling
#pragma once

#include "common/types.hpp"
#include "knowledge/entrypoint/types.hpp"
#include "knowledge/error.hpp"

#include <lapilli/ordered.hpp>

#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace anatomia::knowledge {

// Combine a detected graph with project functions and optional domain constraints.
struct MaterializeEntryPointInput {
    std::shared_ptr<const entrypoints::EntryPointGraph> graph;
    std::string project_root;
    std::vector<FunctionNode> functions;
    std::optional<lapilli::OrderedSet<std::string>> known_domain_ids;
};

// Build the log records and fingerprint for an analyzed entry-point graph.
[[nodiscard]] KnowledgeResult<CanonicalEntryPointGraph> materialize_entry_point_graph(
    const MaterializeEntryPointInput& input);

} // namespace anatomia::knowledge
