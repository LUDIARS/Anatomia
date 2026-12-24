// Domain: domain-modeling
#pragma once

#include "knowledge/error.hpp"
#include "knowledge/types.hpp"

#include <optional>
#include <string_view>

namespace anatomia::knowledge {

// Bind the draft to the previous head and compute the transaction hash.
[[nodiscard]] KnowledgeResult<KnowledgeTransaction> materialize_transaction(
    const KnowledgeTransactionDraft& draft, std::optional<std::string_view> previous_head);

// Check graph integrity after applying all operations in a transaction.
[[nodiscard]] KnowledgeStatus validate_knowledge_graph(const KnowledgeGraph& state);

// Verify the transaction chain and rebuild the ordered graph from its log text.
[[nodiscard]] KnowledgeResult<KnowledgeGraph> replay_knowledge_log(std::string_view text) noexcept;

// An empty expected_head requires the log still to be empty at the time of the write.
[[nodiscard]] KnowledgeResult<KnowledgeTransaction> write_knowledge_transaction(
    std::string_view path, const KnowledgeTransactionDraft& draft,
    std::optional<std::string_view> expected_head) noexcept;

} // namespace anatomia::knowledge
