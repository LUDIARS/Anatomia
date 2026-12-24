// Domain: domain-modeling
#pragma once

#include "common/types.hpp"
#include "knowledge/domain/types.hpp"
#include "knowledge/error.hpp"

#include <optional>
#include <string>
#include <vector>

namespace anatomia::knowledge {

// Collect clauses and preconditions from the same analyzed project revision.
struct SpecProposalInput {
    std::string project_id;
    std::vector<SpecClause> clauses;
    std::string source_revision;
    std::string analysis_snapshot_id;
    std::optional<std::string> expected_head;
};

// Optional edits to a proposal, including explicit removal of its proposed parent.
struct ProposalEnrichment {
    std::optional<std::string> purpose;
    std::optional<std::vector<std::string>> responsibilities;
    std::optional<DomainBoundary> boundary;
    OptionalNullable<std::string> parent_candidate_id;
};

// Generate reviewable domain candidates from specification clauses.
[[nodiscard]] KnowledgeResult<std::vector<DomainProposal>> propose_domains_from_spec(
    const SpecProposalInput& input);
// Apply selected edits to a copy while preserving the new evidence's provenance.
[[nodiscard]] DomainProposal apply_proposal_enrichment(
    const DomainProposal& proposal, const ProposalEnrichment& enrichment,
    const DomainProposal::ModelEvidence& evidence);

} // namespace anatomia::knowledge
