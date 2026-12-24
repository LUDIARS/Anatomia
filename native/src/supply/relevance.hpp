// Domain: supply-verify
#pragma once

#include "common/types.hpp"
#include "providers/types.hpp"

#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::supply {

inline constexpr std::string_view kRelevanceVersion = "relevance-v1";

// Requested result counts and optional provider for ranking.
struct RelevanceOptions {
    std::optional<double> top_clauses;
    std::optional<double> top_exemplars;
    providers::EmbeddingClient embedder;
};

// Select the clauses most relevant to the task.
[[nodiscard]] std::vector<SpecClause> rank_spec_clauses(
    std::string_view task, std::span<const SpecClause> clauses,
    const RelevanceOptions& opts = RelevanceOptions{});
// Rank candidate implementations against the task description.
[[nodiscard]] std::vector<FunctionNode> rank_exemplars(
    std::string_view task, std::span<const FunctionNode> functions,
    const RelevanceOptions& opts = RelevanceOptions{});
// Extract tokens shared by task and candidate scoring.
[[nodiscard]] std::vector<std::string> tokenize_relevance_text(std::string_view text);

} // namespace anatomia::supply
