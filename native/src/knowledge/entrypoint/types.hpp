// Domain: domain-modeling
#pragma once

#include "knowledge/error.hpp"
#include "knowledge/types.hpp"

#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace anatomia::entrypoints {
struct EntryPointGraph;
} // namespace anatomia::entrypoints

namespace anatomia::project {
struct Project;
} // namespace anatomia::project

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

// Resolve all entry-point reads relative to the project's chosen write root.
struct EntryPointKnowledgePaths {
    std::string write_root;
    std::string knowledge_log_path;
    std::string generated_root;
    std::string manifest_path;
};

// Keep the saved manifest and the reasons it may require synchronization.
struct EntryPointInspection {
    std::optional<EntryPointGraphManifest> manifest;
    std::optional<std::string> knowledge_head;
    std::string source_revision;
    bool stale = false;
    std::vector<std::string> stale_reasons;
};

// G1 callers can type-check inspection without linking the project file operations.
using ResolveEntryPointKnowledgePaths =
    KnowledgeResult<EntryPointKnowledgePaths>(const project::Project&);
using ComputeEntryPointSourceRevision =
    KnowledgeResult<std::string>(const project::Project&) noexcept;
using ReadProjectEntryPointInspection =
    KnowledgeResult<EntryPointInspection>(const project::Project&) noexcept;

} // namespace anatomia::knowledge
