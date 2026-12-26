#pragma once

#include "core/analyze.hpp"

#include <span>

namespace anatomia::cache {
class EmbeddingContext;
} // namespace anatomia::cache

namespace anatomia::core {
// An application with repeated analyses owns the embedding cache across runs.
[[nodiscard]] Expected<AnalysisContext, AnalysisError> analyze_in_context(
    std::string_view root, const AnalyzeOptions& options, cache::EmbeddingContext& embeddings);

namespace detail {
// Resolve the repository's JSON ontology before the first AST is released.
[[nodiscard]] Expected<domains::DomainOntology, domains::DomainDiagnostic> ontology_for(
    std::string_view root, const AnalyzeOptions& options);
// Parse, anchor and detach each file before retaining the next tree.
[[nodiscard]] Expected<std::monostate, AnalysisError> collect_sources(
    AnalysisContext& context, const AnalyzeOptions& options,
    std::span<const std::string> discovered, const domains::DomainOntology* ontology,
    std::optional<domains::DomainDiagnostic>& domain_failure);
// Detect both roles and then compile the supply rules, preserving earlier results on failure.
[[nodiscard]] Expected<std::monostate, AnalysisError> detect(
    AnalysisContext& context, const AnalyzeOptions& options,
    const domains::DomainOntology& ontology);
// Link the ordered markdown roots and overlay the latest ratifications even on a cache hit.
[[nodiscard]] Expected<std::monostate, AnalysisError> link_specs(
    AnalysisContext& context, const AnalyzeOptions& options, cache::EmbeddingContext& embeddings);
// The filesystem warning policy is independent of per-file quiet mode.
void warn_walk(std::string_view message);
} // namespace detail
} // namespace anatomia::core
