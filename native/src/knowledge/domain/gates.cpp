#include "knowledge/domain/gates.hpp"

#include "domains/workflow/file_rollback.hpp"
#include "knowledge/log.hpp"
#include "knowledge/sync.hpp"

#include <lapilli/crypto.hpp>
#include <lapilli/fs.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <array>
#include <fstream>

namespace anatomia::knowledge::detail {
KnowledgeResult<KnowledgeGraph> gate_state(const std::string& path,
                                           const std::optional<std::string>& expected,
                                           std::string_view gate) {
    auto state = read_local_state(path);
    if (state && state->head != expected)
        return Unexpected{KnowledgeFailure{
            KnowledgeError::HeadConflict,
            "Gate " + std::string{gate} + " head conflict: expected " + expected.value_or("null") +
                ", got " + state->head.value_or("null"),
            KnowledgeHeadConflictError{expected, state->head}}};
    return state;
}
bool already_approved(const KnowledgeGraph& state, const std::string& id) {
    return std::ranges::any_of(state.transactions, [&](const auto& tx) {
        return std::ranges::find(tx.provenance.proposal_ids, id) !=
               tx.provenance.proposal_ids.end();
    });
}
KnowledgeTransactionDraft approval_draft(std::string gate, std::vector<std::string> ids,
                                         const std::string& snapshot, const std::string& revision,
                                         const OptionalNullable<std::string>& review) {
    KnowledgeTransactionDraft draft;
    draft.analysis_snapshot_id = snapshot;
    draft.origin = KnowledgeTransactionDraft::Origin::HumanApproval;
    draft.source_revisions = {{"spec", nullptr}, {"code", nullptr}, {"trace", nullptr}};
    draft.source_revisions[gate == "b" ? "code" : "spec"] = revision;
    draft.provenance.approval.review_ref = review;
    draft.provenance.proposal_ids = ids;
    std::ranges::sort(ids, lapilli::text::JsLess{});
    std::string joined;
    for (std::size_t i = 0; i < ids.size(); ++i) {
        if (i) joined += '\n';
        joined += ids.at(i);
    }
    draft.transaction_id =
        "tx:gate-" + gate + "/" + lapilli::crypto::sha256_hex(joined).substr(0, 24);
    return draft;
}
KnowledgeStatus check_okf_writes(const std::vector<SemanticOkfWrite>& files,
                                 std::string_view name) {
    for (const auto& file : files) {
        const auto previous = read_optional(lapilli::fs::from_utf8(file.path));
        if (previous && (!file.expected_content_hash ||
                         sha256_digest(*previous) != *file.expected_content_hash))
            return knowledge_failure(KnowledgeError::Conflict,
                                     std::string{name} + " OKF merge conflict: " + file.path);
    }
    return std::monostate{};
}
KnowledgeResult<KnowledgeTransaction> write_approved(const std::vector<SemanticOkfWrite>& files,
                                                     const std::string& log,
                                                     const KnowledgeTransactionDraft& draft,
                                                     const std::optional<std::string>& expected,
                                                     WriteMode mode) {
    std::vector<std::string> paths{log};
    for (const auto& file : files) paths.push_back(file.path);
    std::optional<KnowledgeFailure> cause;
    auto result = domains::with_file_rollback<KnowledgeTransaction>(
        paths, [&]() -> domains::WorkflowResult<KnowledgeTransaction> {
            for (const auto& file : files) {
                const auto path = lapilli::fs::from_utf8(file.path);
                if (mode == WriteMode::Replace)
                    lapilli::fs::write_file(path, file.content);
                else {
                    std::ofstream output;
                    output.exceptions(std::ios::failbit | std::ios::badbit);
                    output.open(path, std::ios::out | std::ios::binary | std::ios::noreplace);
                    output << file.content;
                    output.close();
                }
            }
            auto tx = write_knowledge_transaction(log, draft, expected);
            if (tx) return std::move(*tx);
            cause = tx.error();
            return Unexpected{domains::WorkflowFailure{domains::WorkflowCause{
                domains::WorkflowDiagnostic{domains::WorkflowError::Io, cause->message}}}};
        });
    if (result) return std::move(*result);
    if (const auto* error = std::get_if<domains::FileRollbackError>(&result.error()))
        return knowledge_failure(KnowledgeError::Io,
                                 "workflow write failed and " +
                                     std::to_string(error->restore_errors.size()) +
                                     " before image(s) could not be restored");
    if (cause) return Unexpected{*cause};
    const auto& error = std::get<domains::WorkflowCause>(result.error());
    return knowledge_failure(KnowledgeError::Io,
                             std::visit([](const auto& e) { return e.message; }, error));
}
Json evidence_json(const std::vector<DomainAssignmentCandidate::Evidence>& evidence) {
    static constexpr auto kKinds = std::to_array<std::string_view>(
        {"explicit-annotation", "ratified-spec-link", "signature", "call-neighborhood",
         "path-pattern", "name-pattern", "negative-boundary"});
    auto rows = Json::array();
    for (const auto& item : evidence) {
        Json row = {{"kind", kKinds.at(static_cast<std::size_t>(item.kind))},
                    {"detail", item.detail},
                    {"confidence", item.confidence}};
        if (item.source_anchor) row["sourceAnchor"] = *item.source_anchor;
        rows.push_back(std::move(row));
    }
    return rows;
}
bool projection_stale(const std::function<KnowledgeStatus()>& rebuild) noexcept {
    try {
        return rebuild && !rebuild();
    } catch (...) {
        return true;
    }
}
KnowledgeResult<GateBResult> complete_edit(KnowledgeTransaction transaction,
                                           const std::function<KnowledgeStatus()>& rebuild,
                                           const std::function<KnowledgeResult<Json>()>& analyze) {
    GateBResult result{std::move(transaction), nullptr, projection_stale(rebuild)};
    if (analyze) {
        auto residual = analyze();
        if (!residual) return Unexpected{residual.error()};
        result.residual = std::move(*residual);
    }
    return result;
}
} // namespace anatomia::knowledge::detail
