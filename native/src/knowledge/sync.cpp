#include "sync.hpp"

#include "canonical_json.hpp"
#include "derived.hpp"
#include "log_record.hpp"

#include <lapilli/crypto.hpp>
#include <lapilli/fs.hpp>
#include <lapilli/text.hpp>

#include <algorithm>

namespace anatomia::knowledge::detail {
KnowledgeResult<KnowledgeGraph> read_local_state(std::string_view path) {
    const auto bytes = read_optional(lapilli::fs::from_utf8(path));
    return replay_knowledge_log(bytes ? lapilli::text::sanitize_utf8(*bytes) : "");
}

namespace {
bool owned(const std::optional<Json>& data, const std::string& owner) {
    return data && data->contains("derivedOwner") && data->at("derivedOwner") == owner;
}

KnowledgeResult<std::string> encoded_set(const ReplaceDerivedSet& set) {
    KnowledgeTransaction tx;
    tx.operations.emplace_back(set);
    return canonical_json(transaction_record(tx).at("operations").at(0));
}

KnowledgeResult<bool> same_set(const KnowledgeGraph& before, const ReplaceDerivedSet& desired) {
    ReplaceDerivedSet current{desired.owner, {}, {}};
    for (const auto& [id, node] : before.nodes)
        if (owned(node.data, desired.owner)) current.nodes.push_back(node);
    for (const auto& [id, edge] : before.edges)
        if (owned(edge.evidence, desired.owner)) current.edges.push_back(edge);
    std::ranges::stable_sort(current.nodes, precedes_id, &KnowledgeNode::id);
    std::ranges::stable_sort(current.edges, precedes_id, &KnowledgeEdge::id);
    const auto left = encoded_set(current);
    if (!left) return Unexpected{left.error()};
    const auto right = encoded_set(desired);
    if (!right) return Unexpected{right.error()};
    return *left == *right;
}

std::string wire_kind(const KnowledgeNode& node) {
    KnowledgeTransaction tx;
    tx.operations.emplace_back(UpsertNode{node});
    return transaction_record(tx).at("operations").at(0).at("record").at("kind").get<std::string>();
}

KnowledgeResult<KnowledgeTransactionDraft> sync_draft(const SyncInputView& input,
                                                      ReplaceDerivedSet set) {
    Json key = {{"fingerprint", input.fingerprint}, {"head", nullptr}};
    if (input.expected) key["head"] = *input.expected;
    const auto bytes = canonical_json(key);
    if (!bytes) return Unexpected{bytes.error()};
    KnowledgeTransactionDraft draft;
    draft.transaction_id =
        "tx:" + input.feature + "-sync/" + lapilli::crypto::sha256_hex(*bytes).substr(0, 24);
    draft.analysis_snapshot_id = input.feature + ":" + std::string{input.fingerprint};
    draft.source_revisions = {{"spec", nullptr}, {"code", input.revision}, {"trace", nullptr}};
    draft.origin = KnowledgeTransactionDraft::Origin::CodeSync;
    draft.operations.emplace_back(std::move(set));
    draft.provenance.approval.kind = KnowledgeTransactionDraft::Approval::Kind::Automatic;
    return draft;
}
} // namespace

KnowledgeResult<CommittedSet> commit_set(const SyncInputView& input,
                                         const std::vector<KnowledgeNode>& nodes,
                                         const std::vector<KnowledgeEdge>& edges) {
    if (input.current_revision) {
        const auto revision = input.current_revision();
        if (!revision) return Unexpected{revision.error()};
        if (*revision != input.revision)
            return knowledge_failure(KnowledgeError::StaleRevision,
                                     input.feature + " source revision changed before sync");
    }
    const auto before = read_local_state(input.path);
    if (!before) return Unexpected{before.error()};
    if (before->head != input.expected)
        return knowledge_failure(KnowledgeError::HeadConflict,
                                 input.feature + " sync head conflict: expected " +
                                     input.expected.value_or("null") + ", got " +
                                     before->head.value_or("null"));
    ReplaceDerivedSet desired{input.owner, {}, edges};
    for (const auto& node : nodes) {
        const auto* existing = before->nodes.get(node.id);
        if (input.feature == "entry-point" && existing) {
            if (existing->kind != node.kind)
                return knowledge_failure(
                    KnowledgeError::Conflict,
                    "entry-point node " + node.id + " conflicts with " + wire_kind(*existing));
            if (node.kind == KnowledgeNodeKind::CodeSymbol && !owned(existing->data, input.owner))
                continue;
        }
        desired.nodes.push_back(node);
    }
    if (before->head) {
        const auto same = same_set(*before, desired);
        if (!same) return Unexpected{same.error()};
        if (*same) return CommittedSet{*before->head, {}};
    }
    const auto draft = sync_draft(input, std::move(desired));
    if (!draft) return Unexpected{draft.error()};
    auto tx = write_knowledge_transaction(input.path, *draft, input.expected);
    if (!tx) return Unexpected{tx.error()};
    return CommittedSet{tx->transaction_hash, std::move(*tx)};
}
} // namespace anatomia::knowledge::detail
