// Domain: domain-modeling
#pragma once

#include "common/types.hpp"
#include "domains/authoring/draft.hpp"
#include "domains/workflow/error.hpp"

#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::domains {

namespace discovery {
struct OrphanFeatureGroup;
struct OrphanFunctionLocation;
struct OrphanInvestigation;
} // namespace discovery

inline constexpr std::string_view kOrphanProposalPromptVersion = "2";

// Structured scope, dependencies and acceptance criteria for human review.
struct GeneratedDomainSpecDraft {
    std::string title;
    std::string purpose;
    std::vector<std::string> responsibilities;
    std::vector<std::string> in_scope;
    std::vector<std::string> out_of_scope;
    std::vector<std::string> dependencies;
    std::vector<std::string> acceptance_criteria;
    std::vector<std::string> assumptions;
    std::vector<std::string> open_questions;
};

// Bind a proposed domain and spec to the source locations and snapshots that support it.
struct OrphanDomainProposal {
    static constexpr std::string_view kOrigin = "orphan-group";
    std::string proposal_id;
    std::string snapshot_id;
    std::string spec_snapshot_id;
    std::string group_id;
    DomainDraft domain;
    GeneratedDomainSpecDraft spec;
    std::vector<discovery::OrphanFunctionLocation> evidence;
};

// The workflow layer encodes one proposal per key in the shared JSON cache.
using OrphanProposalCache = cache::ICacheStore;

// Limit proposal generation to selected groups. The caller owns the optional cache for the
// duration of generation.
struct OrphanProposalOptions {
    std::optional<std::vector<std::string>> group_ids;
    OrphanProposalCache* cache = nullptr;
    std::optional<std::string> model_id;
};

// Fingerprint the spec clauses used to decide whether approval evidence is current.
[[nodiscard]] WorkflowResult<std::string> orphan_spec_snapshot_id(
    std::span<const SpecClause> spec_clauses);
// Derive membership expressions for a group of unassigned functions.
[[nodiscard]] std::vector<std::string> membership_patterns(
    const discovery::OrphanFeatureGroup& group);
// Combine group evidence and relevant clauses into a reviewable generation request.
[[nodiscard]] std::string assemble_orphan_proposal_prompt(
    const discovery::OrphanFeatureGroup& group, std::span<const SpecClause> spec_clauses);
// Generate draft proposals through an injected completion function before any approval.
[[nodiscard]] WorkflowResult<std::vector<OrphanDomainProposal>> synthesize_orphan_domain_proposals(
    const discovery::OrphanInvestigation& investigation, std::span<const SpecClause> spec_clauses,
    const DraftCompletion& llm, const OrphanProposalOptions& options = OrphanProposalOptions{});

} // namespace anatomia::domains
