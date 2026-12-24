// Domain: domain-modeling
#pragma once

#include "domains/authoring/types.hpp"
#include "domains/workflow/gate_state.hpp"

#include <cstddef>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::domains {

// Bind the proposed drafts and any explicit overrides to a reviewed snapshot.
struct ApplyGateAApprovalInput {
    std::string repo_root;
    std::string ontology_dir;
    std::string expected_snapshot_id;
    std::vector<DomainDraft> drafts;
    std::optional<std::vector<std::string>> override_names;
    std::function<WorkflowResult<std::string>(std::span<const EditableDomainDef>)> compute_snapshot;
};

// Summarize retained and overridden names alongside ordinary reconciliation outcomes.
struct GateAReconcileSummary {
    std::vector<std::string> added;
    std::vector<std::string> updated;
    std::vector<std::string> accepted;
    std::vector<std::string> preserved;
    std::vector<std::string> overridden;
    std::size_t total = 0;
};

// Return the persisted gate, merged definitions and affected files to the caller.
struct ApplyGateAApprovalResult {
    std::string snapshot_id;
    std::vector<EditableDomainDef> definitions;
    ReconcileResult reconcile;
    GateAReconcileSummary applied;
    DomainDiscoveryGateState gate;
    std::vector<std::string> written_domain_paths;
};

// Inject reads, document discovery, writes and gate persistence for one approval.
struct GateAApprovalPersistence {
    std::function<WorkflowResult<std::vector<EditableDomainDef>>(std::string_view)>
        load_definitions;
    std::function<WorkflowResult<std::vector<std::string>>(std::string_view)> list_definition_paths;
    std::function<WorkflowResult<std::vector<std::string>>(std::string_view,
                                                           std::span<const EditableDomainDef>)>
        save_definitions;
    std::function<WorkflowResult<DomainDiscoveryGateState>(std::string_view, std::string_view,
                                                           std::span<const EditableDomainDef>)>
        save_approval;
};

// Recheck the snapshot and reconcile approved definitions. Any persistence callbacks are borrowed
// from the caller through the operation.
[[nodiscard]] WorkflowResult<ApplyGateAApprovalResult> apply_gate_a_approval(
    const ApplyGateAApprovalInput& input,
    const GateAApprovalPersistence* persistence = nullptr) noexcept;

} // namespace anatomia::domains
