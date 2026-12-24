// Domain: domain-modeling
#pragma once

#include "common/types.hpp"
#include "knowledge/domain/types.hpp"
#include "knowledge/error.hpp"

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace anatomia::knowledge {

// Bind reviewed ownership actions to a code revision and expected log head.
struct GateBApproval {
    bool confirm_apply = false;
    std::vector<DomainAssignmentAction> actions;
    std::optional<std::string> expected_head;
    std::string code_revision;
    std::optional<std::string> review_ref;
};

// Supply trusted project locations and callbacks to recheck residuals after approval.
struct GateBRequest : GateBApproval {
    std::string repo_root;
    std::string knowledge_log_path;
    std::string analysis_snapshot_id;
    std::function<KnowledgeResult<Json>()> residual_analysis;
    std::function<KnowledgeStatus()> rebuild_projections;
};

// Report the committed assignment and the residual analysis independently of projection status.
struct GateBResult {
    static constexpr bool kCanonicalCommitted = true;
    KnowledgeTransaction transaction;
    Json residual;
    bool projections_stale = false;
};

// Commit approved symbol assignments and recompute outstanding work.
[[nodiscard]] KnowledgeResult<GateBResult> apply_gate_b(const GateBRequest& request) noexcept;

} // namespace anatomia::knowledge
