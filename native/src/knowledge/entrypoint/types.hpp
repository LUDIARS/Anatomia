#pragma once

#include "knowledge/types.hpp"

#include <memory>
#include <string>
#include <vector>

namespace anatomia::entrypoints {
struct EntryPointGraph;
} // namespace anatomia::entrypoints

namespace anatomia::knowledge {

// Share the immutable graph owned by the entrypoints layer. In the manifest its nodes/edges
// serialize as graphNodes/graphEdges, distinct from the log records below.
struct CanonicalEntryPointGraph {
    std::string project_id;
    std::string source_revision;
    std::string definition_fingerprint;
    std::shared_ptr<const entrypoints::EntryPointGraph> graph;
    std::vector<KnowledgeNode> nodes;
    std::vector<KnowledgeEdge> edges;
};

// Bind the generated graph to its project, source and knowledge head.
struct EntryPointGraphManifest {
    static constexpr int kSchemaVersion = 1;
    static constexpr int kProjectionSchema = 1;
    std::string project_id;
    std::string knowledge_head;
    std::string source_revision;
    std::string definition_fingerprint;
    std::shared_ptr<const entrypoints::EntryPointGraph> graph;
};

} // namespace anatomia::knowledge
