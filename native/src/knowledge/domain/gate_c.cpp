#include "knowledge/domain/gate_c.hpp"

#include "knowledge/domain/gates.hpp"
#include "knowledge/projection_text.hpp"

#include <algorithm>
#include <array>
#include <set>

namespace anatomia::knowledge {
namespace {
KnowledgeResult<KnowledgeTransaction> commit_semantic(const GateCRequest& request,
                                                      const std::vector<std::string>& ids) {
    const auto state = detail::gate_state(request.knowledge_log_path, request.expected_head, "C");
    if (!state) return Unexpected{state.error()};
    for (const auto& id : ids)
        if (detail::already_approved(*state, id))
            return detail::knowledge_failure(KnowledgeError::Conflict,
                                             "semantic proposal already approved: " + id);
    auto writes = request.okf_writes;
    const auto status = detail::check_okf_writes(writes, "semantic");
    if (!status) return Unexpected{status.error()};
    for (auto& write : writes) write.content = detail::normalize_lines(write.content);
    constexpr auto kKinds =
        std::to_array<std::string_view>({"split", "merge", "boundary", "hierarchy"});
    auto draft = detail::approval_draft(
        "c/" + std::string{kKinds.at(static_cast<std::size_t>(request.kind))}, ids,
        request.analysis_snapshot_id, request.source_revision, request.review_ref);
    draft.operations = request.operations;
    draft.received_operations = request.received_operations;
    return detail::write_approved(writes, request.knowledge_log_path, draft, request.expected_head);
}
} // namespace
KnowledgeResult<GateCResult> apply_gate_c(const GateCRequest& request) noexcept {
    try {
        if (!request.confirm_apply)
            return detail::knowledge_failure(KnowledgeError::InvalidInput,
                                             "Gate C requires confirmApply=true");
        if (request.proposals.empty())
            return detail::knowledge_failure(KnowledgeError::InvalidInput,
                                             "Gate C requires proposals");
        if (std::ranges::any_of(request.proposals,
                                [&](const auto& p) { return p.kind != request.kind; }))
            return detail::knowledge_failure(
                KnowledgeError::InvalidInput,
                "Gate C proposal kind does not match the requested operation");
        std::vector<std::string> ids;
        for (const auto& proposal : request.proposals) {
            if (proposal.source_revision != request.source_revision ||
                proposal.analysis_snapshot_id != request.analysis_snapshot_id ||
                proposal.expected_head != request.expected_head)
                return detail::knowledge_failure(KnowledgeError::StaleRevision,
                                                 "stale semantic proposal " + proposal.proposal_id);
            ids.push_back(proposal.proposal_id);
        }
        if (std::set<std::string>(ids.begin(), ids.end()).size() != ids.size())
            return detail::knowledge_failure(KnowledgeError::InvalidInput,
                                             "Gate C contains duplicate proposals");
        auto tx = detail::locked_write<KnowledgeTransaction>(
            request.repo_root, request.workflow_root,
            [&] { return commit_semantic(request, ids); });
        if (!tx) return Unexpected{tx.error()};
        return detail::complete_edit(std::move(*tx), request.rebuild_projections,
                                     request.residual_analysis);
    } catch (const std::exception& ex) {
        return detail::knowledge_failure(KnowledgeError::Io, ex.what());
    }
}
} // namespace anatomia::knowledge
