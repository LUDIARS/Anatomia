#pragma once
#include "artifact_writer.hpp"
#include "persistence.hpp"

namespace anatomia::knowledge::detail {
// Replay an optional local log, treating only a missing file as a new history.
[[nodiscard]] KnowledgeResult<KnowledgeGraph> read_local_state(std::string_view path);
// A sync may have committed an authoritative change even if its later projection fails.
struct CommittedSet {
    std::string head;
    std::optional<KnowledgeTransaction> transaction;
};
// Keep the check, ownership comparison and conditional write shared between the two graph types.
// Views and references borrow the graph and request for the duration of commit_set.
struct SyncInputView {
    std::string feature;
    std::string owner;
    std::string_view revision;
    std::string_view fingerprint;
    std::string_view path;
    const std::optional<std::string>& expected;
    const ReadSourceRevision& current_revision;
};
// Return the previous head when the owned node and edge sets are unchanged.
[[nodiscard]] KnowledgeResult<CommittedSet> commit_set(const SyncInputView& input,
                                                       const std::vector<KnowledgeNode>& nodes,
                                                       const std::vector<KnowledgeEdge>& edges);

// Recheck the log and source before replacing any generated artifact.
template <class Result, class Graph, class Request, class Build>
KnowledgeResult<Result> sync_graph(const Request& request, const Graph& graph, std::string feature,
                                   std::string owner, Build build) noexcept {
    try {
        const SyncInputView input{std::move(feature),
                                  std::move(owner),
                                  graph.source_revision,
                                  graph.definition_fingerprint,
                                  request.knowledge_log_path,
                                  request.expected_head,
                                  request.read_current_source_revision};
        auto committed = commit_set(input, graph.nodes, graph.edges);
        if (!committed) return Unexpected{committed.error()};
        Result result;
        result.canonical_changed = committed->transaction.has_value();
        result.transaction = std::move(committed->transaction);
        result.knowledge_head = std::move(committed->head);
        auto projection = build(graph, result.knowledge_head);
        if (!projection) return Unexpected{projection.error()};
        result.manifest = std::move(projection->manifest);
        GeneratedWriteRequest write;
        write.generated_root = request.generated_root;
        write.artifacts = std::move(projection->artifacts);
        write.knowledge_head = result.knowledge_head;
        write.source_revision = graph.source_revision;
        write.source_fingerprint = graph.definition_fingerprint;
        write.read_current_source_revision = request.read_current_source_revision;
        write.read_current_knowledge_head =
            [&request]() -> KnowledgeResult<std::optional<std::string>> {
            const auto state = read_local_state(request.knowledge_log_path);
            if (!state) return Unexpected{state.error()};
            return state->head;
        };
        auto published = write_generated_artifacts(write);
        if (published)
            result.projection = std::move(*published);
        else {
            result.projections_stale = true;
            result.projection_error = published.error().message;
        }
        return result;
    } catch (const std::exception& error) {
        return knowledge_failure(KnowledgeError::Io, error.what());
    }
}
} // namespace anatomia::knowledge::detail
