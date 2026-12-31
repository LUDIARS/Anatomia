#include "knowledge/domain/gate_b.hpp"

#include "knowledge/domain/gates.hpp"
#include "knowledge/log.hpp"

#include <lapilli/fs.hpp>

#include <algorithm>

namespace anatomia::knowledge {
namespace {
using Action = DomainAssignmentAction;
using Operations = std::vector<KnowledgeOperation>;
using Edge = KnowledgeEdgeKind;

// Keep the evidence of a request verbatim. A missing list is left out, as JSON.stringify does.
void add_evidence(Json& target, std::string_view key, const Action& action, std::string_view field,
                  const std::vector<DomainAssignmentCandidate::Evidence>& typed) {
    if (!action.received)
        target[key] = detail::evidence_json(typed);
    else if (action.received->contains(field))
        target[key] = action.received->at(field);
}
KnowledgeNode symbol_record(const CodeSymbolEvidence& symbol) {
    const RevisionEvidence revision{symbol.source_revision, symbol.content_fingerprint,
                                    symbol.source_path,
                                    SourceLines{symbol.start_line, symbol.end_line}};
    Json data = {{"language", symbol.language},
                 {"qualifiedName", symbol.qualified_name},
                 {"signature", symbol.signature},
                 {"signatureShape", symbol.signature_shape}};
    return {symbol.symbol_id, KnowledgeNodeKind::CodeSymbol, {}, revision, std::move(data)};
}
std::optional<std::string> current_owner(const KnowledgeGraph& state, const std::string& symbol) {
    for (const auto& [id, edge] : state.edges)
        if (edge.kind == Edge::DomainOwnsCode && edge.to == symbol) return edge.from;
    return {};
}
KnowledgeStatus append_assignment(const KnowledgeGraph& state, const Action& action,
                                  Operations& operations) {
    const auto& symbol = action.symbol.symbol_id;
    const auto owner = current_owner(state, symbol);
    if (owner != action.before_owner)
        return detail::knowledge_failure(KnowledgeError::Conflict,
                                         "assignment before-owner conflict for " + symbol);
    const auto& target = action.after_owner;
    const bool assigning = target && !target->empty();
    if (assigning) {
        const auto* node = state.nodes.get(*target);
        if (!node || node->kind != KnowledgeNodeKind::Domain)
            return detail::knowledge_failure(
                KnowledgeError::Missing, "assignment target is not an approved domain: " + *target);
        if (node->data && node->data->contains("assignable") &&
            node->data->at("assignable") == false)
            return detail::knowledge_failure(KnowledgeError::Conflict,
                                             "aggregate domain cannot own code: " + *target);
    }
    operations.emplace_back(UpsertNode{symbol_record(action.symbol)});
    if (owner && !owner->empty() && owner != target)
        for (const auto& [id, edge] : state.edges)
            if (edge.kind == Edge::DomainOwnsCode && edge.to == symbol)
                operations.emplace_back(RemoveEdge{id});
    if (action.action == AssignmentActionKind::Abstain) return std::monostate{};
    if (assigning) {
        Json evidence = {{"proposalId", action.proposal_id},
                         {"rationale", action.rationale},
                         {"confidence", action.confidence}};
        add_evidence(evidence, "positive", action, "positiveEvidence", action.positive_evidence);
        add_evidence(evidence, "negative", action, "negativeEvidence", action.negative_evidence);
        operations.emplace_back(
            UpsertEdge{{"domain-owns-code:" + *target + "->" + symbol, Edge::DomainOwnsCode,
                        *target, symbol, std::move(evidence)}});
    }
    const auto& related = action.related_domain_ids;
    for (const auto& [id, edge] : state.edges)
        if (edge.kind == Edge::DomainUsesCode && edge.to == symbol &&
            std::ranges::find(related, edge.from) == related.end())
            operations.emplace_back(RemoveEdge{id});
    for (const auto& domain : related) {
        if (!state.nodes.has(domain))
            return detail::knowledge_failure(
                KnowledgeError::Missing, "related assignment references unknown domain " + domain);
        operations.emplace_back(
            UpsertEdge{{"domain-uses-code:" + domain + "->" + symbol, Edge::DomainUsesCode, domain,
                        symbol, Json{{"proposalId", action.proposal_id}}}});
    }
    return std::monostate{};
}
KnowledgeResult<KnowledgeTransaction> commit_assignments(const GateBRequest& request) {
    const auto state = detail::gate_state(request.knowledge_log_path, request.expected_head, "B");
    if (!state) return Unexpected{state.error()};
    Operations operations;
    std::vector<std::string> ids;
    for (const auto& action : request.actions) {
        const auto& id = action.proposal_id;
        if (action.malformed && !action.received)
            return detail::knowledge_failure(KnowledgeError::InvalidInput, *action.malformed);
        if (action.analysis_snapshot_id != request.analysis_snapshot_id ||
            action.expected_head != request.expected_head)
            return detail::knowledge_failure(KnowledgeError::StaleRevision,
                                             "stale assignment proposal " + id);
        if (action.malformed)
            return detail::knowledge_failure(KnowledgeError::InvalidInput, *action.malformed);
        if (action.symbol.source_revision != request.code_revision)
            return detail::knowledge_failure(KnowledgeError::StaleRevision,
                                             "stale code evidence " + id);
        if (detail::already_approved(*state, id))
            return detail::knowledge_failure(KnowledgeError::Conflict,
                                             "assignment proposal already approved: " + id);
        const auto status = append_assignment(*state, action, operations);
        if (!status) return Unexpected{status.error()};
        ids.push_back(id);
    }
    auto draft = detail::approval_draft("b", std::move(ids), request.analysis_snapshot_id,
                                        request.code_revision, request.review_ref);
    draft.operations = std::move(operations);
    return write_knowledge_transaction(request.knowledge_log_path, draft, request.expected_head);
}
} // namespace
KnowledgeResult<GateBResult> apply_gate_b(const GateBRequest& request) noexcept {
    try {
        if (!request.confirm_apply)
            return detail::knowledge_failure(KnowledgeError::InvalidInput,
                                             "Gate B requires confirmApply=true");
        if (request.actions.empty())
            return detail::knowledge_failure(KnowledgeError::InvalidInput,
                                             "Gate B requires at least one assignment action");
        const auto parent =
            lapilli::fs::to_utf8(lapilli::fs::from_utf8(request.knowledge_log_path).parent_path());
        auto tx = detail::locked_write<KnowledgeTransaction>(
            request.repo_root, parent, [&] { return commit_assignments(request); });
        if (!tx) return Unexpected{tx.error()};
        return detail::complete_edit(std::move(*tx), request.rebuild_projections,
                                     request.residual_analysis);
    } catch (const std::exception& ex) {
        return detail::knowledge_failure(KnowledgeError::Io, ex.what());
    }
}
} // namespace anatomia::knowledge
