#include "log_record.hpp"

#include "persistence.hpp"

#include <lorica/checked_integer.hpp>

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace anatomia::knowledge::detail {
namespace {
using Draft = KnowledgeTransactionDraft;

constexpr auto kNodes = std::to_array<std::string_view>(
    {"domain", "spec-document", "spec-clause", "code-symbol", "program-domain", "scene",
     "scene-element", "entry-point", "refactoring-proposal"});
constexpr auto kOrigins =
    std::to_array<std::string_view>({"human-approval", "code-sync", "migration"});
constexpr auto kApprovals =
    std::to_array<std::string_view>({"human", "agent", "automatic", "migration"});

Json node_record(const KnowledgeNode& node) {
    const auto& source = node.revision;
    Json revision = {{"sourceRevision", source.source_revision},
                     {"contentFingerprint", source.content_fingerprint}};
    if (source.source_path) revision["sourcePath"] = *source.source_path;
    if (source.source_range) {
        revision["sourceRange"] = {{"startLine", source.source_range->start_line},
                                   {"endLine", source.source_range->end_line}};
    }
    Json record = {{"id", node.id}, {"kind", kNodes.at(static_cast<std::size_t>(node.kind))}};
    if (node.aliases) record["aliases"] = *node.aliases;
    record["revision"] = std::move(revision);
    if (node.data) record["data"] = *node.data;
    return record;
}

Json edge_record(const KnowledgeEdge& edge) {
    Json record = {{"id", edge.id},
                   {"kind", kEdgeRules.at(static_cast<std::size_t>(edge.kind)).name},
                   {"from", edge.from},
                   {"to", edge.to}};
    if (edge.evidence) record["evidence"] = *edge.evidence;
    return record;
}

Json operation_record(const KnowledgeOperation& op) {
    if (const auto* node = std::get_if<UpsertNode>(&op)) {
        return {{"op", "upsert-node"}, {"record", node_record(node->record)}};
    }
    if (const auto* edge = std::get_if<UpsertEdge>(&op)) {
        return {{"op", "upsert-edge"}, {"record", edge_record(edge->record)}};
    }
    if (const auto* node = std::get_if<RemoveNode>(&op))
        return {{"op", "remove-node"}, {"id", node->id}};
    if (const auto* edge = std::get_if<RemoveEdge>(&op))
        return {{"op", "remove-edge"}, {"id", edge->id}};
    const auto& set = std::get<ReplaceDerivedSet>(op);
    Json value = {{"op", "replace-derived-set"},
                  {"owner", set.owner},
                  {"nodes", Json::array()},
                  {"edges", Json::array()}};
    for (const auto& node : set.nodes) value["nodes"].push_back(node_record(node));
    for (const auto& edge : set.edges) value["edges"].push_back(edge_record(edge));
    return value;
}

// Canonical line offsets are serialized as nonnegative integers. Avoid a floating point
// to size_t conversion for values that cannot be represented in the native range.
std::size_t line_number(const Json& value) {
    if (value.is_number_unsigned()) {
        const auto line = lorica::narrow<std::size_t>(value.get<Json::number_unsigned_t>());
        if (line) return *line;
    }
    throw std::out_of_range("knowledge source line is out of range");
}

KnowledgeNode read_node(const Json& value) {
    KnowledgeNode node;
    value.at("id").get_to(node.id);
    const auto kind = std::ranges::find(kNodes, value.value("kind", ""));
    node.kind = static_cast<KnowledgeNodeKind>(kind - kNodes.begin());
    if (value.contains("aliases"))
        node.aliases = value.at("aliases").get<std::vector<std::string>>();
    if (value.contains("data")) node.data = value.at("data");
    if (value.contains("revision")) {
        const auto& source = value.at("revision");
        node.revision.source_revision = source.value("sourceRevision", "");
        node.revision.content_fingerprint = source.value("contentFingerprint", "");
        if (source.contains("sourcePath"))
            node.revision.source_path = source.at("sourcePath").get<std::string>();
        if (source.contains("sourceRange")) {
            const auto& range = source.at("sourceRange");
            node.revision.source_range =
                SourceLines{line_number(range.at("startLine")), line_number(range.at("endLine"))};
        }
    }
    return node;
}

KnowledgeEdge read_edge(const Json& value) {
    KnowledgeEdge edge;
    value.at("id").get_to(edge.id);
    const auto kind = std::ranges::find(kEdgeRules, value.value("kind", ""), &EdgeRuleView::name);
    edge.kind = static_cast<KnowledgeEdgeKind>(kind - kEdgeRules.begin());
    value.at("from").get_to(edge.from);
    value.at("to").get_to(edge.to);
    if (value.contains("evidence")) edge.evidence = value.at("evidence");
    return edge;
}

ReplaceDerivedSet read_derived_set(const Json& value) {
    ReplaceDerivedSet set;
    value.at("owner").get_to(set.owner);
    for (const auto& node : value.at("nodes")) set.nodes.push_back(read_node(node));
    for (const auto& edge : value.at("edges")) set.edges.push_back(read_edge(edge));
    return set;
}

// Replay wire operations in order. Only the graph gets derived owner tags.
KnowledgeStatus read_operation(const Json& value, Draft& draft) {
    const auto op = value.value("op", "undefined");
    auto& ops = draft.operations;
    if (op == "upsert-node")
        ops.emplace_back(UpsertNode{read_node(value.at("record"))});
    else if (op == "upsert-edge")
        ops.emplace_back(UpsertEdge{read_edge(value.at("record"))});
    else if (op == "remove-node")
        ops.emplace_back(RemoveNode{value.at("id").get<std::string>()});
    else if (op == "remove-edge")
        ops.emplace_back(RemoveEdge{value.at("id").get<std::string>()});
    else if (op == "replace-derived-set") {
        ops.emplace_back(read_derived_set(value));
    } else {
        return knowledge_failure(KnowledgeError::InvalidLog, "unknown knowledge operation " + op);
    }
    return std::monostate{};
}
} // namespace

Json draft_record(const KnowledgeTransactionDraft& draft) {
    const auto& provenance = draft.provenance;
    const auto& approval = provenance.approval;
    Json auth = {{"kind", kApprovals.at(static_cast<std::size_t>(approval.kind))}};
    if (const auto* text = std::get_if<std::string>(&approval.review_ref))
        auth["reviewRef"] = *text;
    else if (std::holds_alternative<std::nullptr_t>(approval.review_ref))
        auth["reviewRef"] = nullptr;
    auto operations = Json::array();
    if (draft.received_operations)
        operations = *draft.received_operations;
    else
        for (const auto& op : draft.operations) operations.push_back(operation_record(op));
    return {{"transactionId", draft.transaction_id},
            {"analysisSnapshotId", draft.analysis_snapshot_id},
            {"sourceRevisions", draft.source_revisions},
            {"origin", kOrigins.at(static_cast<std::size_t>(draft.origin))},
            {"operations", std::move(operations)},
            {"provenance",
             {{"proposalIds", provenance.proposal_ids},
              {"approval", std::move(auth)},
              {"generatorSchema", provenance.generator_schema}}}};
}

Json transaction_record(const KnowledgeTransaction& transaction) {
    Json record = {{"schemaVersion", KnowledgeTransaction::kSchemaVersion},
                   {"previousHead", nullptr}};
    if (transaction.previous_head) record["previousHead"] = *transaction.previous_head;
    record.update(draft_record(transaction));
    if (!transaction.transaction_hash.empty())
        record["transactionHash"] = transaction.transaction_hash;
    return record;
}

// Node validates the required envelope separately from optional provenance metadata.
KnowledgeResult<KnowledgeTransaction> read_transaction(const Json& record) {
    KnowledgeTransaction transaction;
    record.at("transactionId").get_to(transaction.transaction_id);
    record.at("transactionHash").get_to(transaction.transaction_hash);
    if (!record.at("previousHead").is_null())
        transaction.previous_head = record.at("previousHead").get<std::string>();
    transaction.analysis_snapshot_id = record.value("analysisSnapshotId", "");
    transaction.source_revisions = record.value("sourceRevisions", Json::object());
    const auto origin = std::ranges::find(kOrigins, record.value("origin", "human-approval"));
    transaction.origin = static_cast<Draft::Origin>(origin - kOrigins.begin());
    if (record.contains("provenance")) {
        const auto& source = record.at("provenance");
        auto& provenance = transaction.provenance;
        provenance.proposal_ids = source.value("proposalIds", std::vector<std::string>{});
        provenance.generator_schema = source.value("generatorSchema", 1.0);
        const auto approval = source.value("approval", Json::object());
        const auto kind = std::ranges::find(kApprovals, approval.value("kind", "human"));
        provenance.approval.kind = static_cast<Draft::Approval::Kind>(kind - kApprovals.begin());
        if (!approval.contains("reviewRef"))
            provenance.approval.review_ref = std::monostate{};
        else if (!approval.at("reviewRef").is_null())
            provenance.approval.review_ref = approval.at("reviewRef").get<std::string>();
    }
    for (const auto& op : record.at("operations")) {
        auto status = read_operation(op, transaction);
        if (!status) return Unexpected{status.error()};
    }
    return transaction;
}

} // namespace anatomia::knowledge::detail
