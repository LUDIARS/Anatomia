// Domain: domain-modeling
#pragma once

#include "knowledge/domain/types.hpp"
#include "knowledge/error.hpp"

#include <optional>
#include <span>
#include <string_view>

namespace anatomia::knowledge {

// Weigh candidates against the current owner and preserve evidence for abstentions.
[[nodiscard]] KnowledgeResult<DomainAssignmentAction> analyze_code_assignment(
    const CodeSymbolEvidence& symbol, std::span<const DomainAssignmentCandidate> candidates,
    std::optional<std::string_view> before_owner, std::string_view analysis_snapshot_id,
    std::optional<std::string_view> expected_head);

} // namespace anatomia::knowledge
