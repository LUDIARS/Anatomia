// Domain: domain-modeling
#pragma once

#include "knowledge/domain/types.hpp"
#include "knowledge/error.hpp"

#include <optional>
#include <span>
#include <string>
#include <vector>

namespace anatomia::knowledge {

// Compare observed and expected ownership with boundary and hierarchy evidence.
struct DomainDriftInput {
    std::string domain_id;
    std::vector<std::string> clause_ids;
    std::vector<std::string> symbol_ids;
    std::vector<std::string> expected_symbol_ids;
    std::optional<std::vector<std::string>> stale_clause_ids;
    std::optional<bool> hierarchy_valid;
    std::optional<bool> contradicts_boundary;
    std::optional<std::vector<std::string>> overlap_domain_ids;
    std::optional<std::vector<std::string>> boundary_drift_evidence;
};

// Bind proposals to the analyzed source, analysis snapshot and graph head.
struct SemanticProposalContext {
    std::string source_revision;
    std::string analysis_snapshot_id;
    std::optional<std::string> expected_head;
};

// Categorize inconsistencies and identify which approval gate can resolve each.
[[nodiscard]] std::vector<DomainDriftFinding> classify_domain_drift(const DomainDriftInput& input);
// Turn findings requiring a semantic change into proposals for Gate C review.
[[nodiscard]] KnowledgeResult<std::vector<SemanticDomainProposal>> propose_semantic_domain_changes(
    std::span<const DomainDriftFinding> findings, const SemanticProposalContext& context);

} // namespace anatomia::knowledge
