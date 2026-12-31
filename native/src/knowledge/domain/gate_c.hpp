#pragma once

#include "common/types.hpp"
#include "knowledge/domain/gate_b.hpp"
#include "knowledge/domain/types.hpp"
#include "knowledge/error.hpp"

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace anatomia::knowledge {

// Proposed OKF text and the content hash expected before an edit.
struct SemanticOkfWrite {
    std::string path;
    std::string content;
    std::optional<std::string> expected_content_hash;
};

// Select a reviewed change kind, supporting proposals and corresponding writes.
struct GateCApproval {
    bool confirm_apply = false;
    SemanticDomainProposal::Kind kind{};
    std::vector<SemanticDomainProposal> proposals;
    std::vector<SemanticOkfWrite> okf_writes;
    std::vector<KnowledgeOperation> operations;
    // Set when the operations came from a request. They replace the typed list.
    std::optional<Json> received_operations = std::nullopt;
    std::optional<std::string> expected_head;
    OptionalNullable<std::string> review_ref = nullptr;
    std::function<KnowledgeStatus()> rebuild_projections;
};

// Bind semantic edits to the project, workflow directory and analysis revision.
struct GateCRequest : GateCApproval {
    std::string repo_root;
    std::string workflow_root;
    std::string knowledge_log_path;
    std::string source_revision;
    std::string analysis_snapshot_id;
    std::function<KnowledgeResult<Json>()> residual_analysis;
};

using GateCResult = GateBResult;
// Commit the approved graph and OKF changes and collect the remaining discrepancies.
[[nodiscard]] KnowledgeResult<GateCResult> apply_gate_c(const GateCRequest& request) noexcept;

} // namespace anatomia::knowledge
