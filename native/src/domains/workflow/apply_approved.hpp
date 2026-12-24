// Domain: domain-modeling
#pragma once

#include "domains/workflow/gate_state.hpp"
#include "domains/workflow/spec_store.hpp"

#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::domains {

// Report both the resulting ontology and the paths touched by a paired write.
struct ApprovedOrphanApplyResult {
    std::vector<EditableDomainDef> definitions;
    std::vector<std::string> written_domains;
    std::vector<std::string> written_specs;
};

// Fresh code and spec snapshots used to recheck the proposed groups.
struct CurrentOrphanApprovalEvidence {
    std::string analysis_snapshot_id;
    std::string spec_snapshot_id;
    std::vector<discovery::OrphanFeatureGroup> candidate_groups;
};

// Approval payload with a callback to reload evidence before writing.
struct ApproveOrphanDomainInput {
    std::string repo_root;
    std::string ontology_dir;
    std::vector<ApprovedOrphanDomainProposal> proposals;
    std::string analysis_snapshot_id;
    std::function<WorkflowResult<CurrentOrphanApprovalEvidence>()> load_current_evidence;
};

// Inject persistence of the post-approval definitions and snapshot.
struct GateBApprovalPersistence {
    std::function<WorkflowResult<DomainDiscoveryGateState>(std::string_view, std::string_view,
                                                           std::span<const EditableDomainDef>)>
        save_approval;
};

// Return the updated approval record with the files written.
struct ApprovedOrphanGateApplyResult : ApprovedOrphanApplyResult {
    DomainDiscoveryGateState gate;
};

// Translate the reviewed orphan group into an editable ontology entry.
[[nodiscard]] WorkflowResult<EditableDomainDef> orphan_proposal_to_editable_def(
    const ApprovedOrphanDomainProposal& proposal);
// Persist the approved definitions together with their specification documents.
[[nodiscard]] WorkflowResult<ApprovedOrphanApplyResult> apply_approved_orphan_domains(
    std::string_view repo_root, std::string_view ontology_dir,
    std::span<const ApprovedOrphanDomainProposal> proposals) noexcept;
// Recheck evidence and commit the approval state. The caller owns any borrowed persistence
// callbacks until return.
[[nodiscard]] WorkflowResult<ApprovedOrphanGateApplyResult> approve_and_apply_orphan_domains(
    const ApproveOrphanDomainInput& input,
    const GateBApprovalPersistence* persistence = nullptr) noexcept;

} // namespace anatomia::domains
