#pragma once

#include "knowledge/domain/types.hpp"
#include "knowledge/error.hpp"

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace anatomia::knowledge {

// The adapter supplies only the approval. Roots and authoritative revisions come from the port.
struct GateAApproval {
    bool confirm_apply = false;
    std::vector<DomainProposal> proposals;
    std::vector<DomainHierarchyEdge> hierarchy;
    std::optional<std::string> expected_head;
    OptionalNullable<std::string> review_ref = nullptr;
    // Set when a received proposal cannot be rendered. Stale proposals are reported before it.
    std::optional<std::string> malformed = std::nullopt;
};

// Combine approval with trusted output locations and snapshot preconditions.
struct GateARequest : GateAApproval {
    std::string repo_root;
    std::string service;
    std::string domain_root;
    std::string knowledge_log_path;
    std::optional<std::vector<ApprovedDomain>> existing_domains;
    std::string source_revision;
    std::string analysis_snapshot_id;
    std::function<KnowledgeStatus()> rebuild_projections;
};

// A committed transaction may still require its projections to be rebuilt.
struct GateApplyResult {
    static constexpr bool kCanonicalCommitted = true;
    KnowledgeTransaction transaction;
    bool projections_stale = false;
    std::vector<std::string> written_domain_files;
};

// Apply reviewed definitions and hierarchy to the log and domain documents.
[[nodiscard]] KnowledgeResult<GateApplyResult> apply_gate_a(const GateARequest& request) noexcept;

} // namespace anatomia::knowledge
