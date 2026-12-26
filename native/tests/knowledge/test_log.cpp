#include "cases.hpp"
#include "knowledge/canonical_json.hpp"
#include "knowledge/log.hpp"
#include "knowledge/log_record.hpp"

#include <future>
#include <limits>

namespace anatomia::knowledge {
namespace {
void check_initial_symbols(std::string_view prefix) {
    const auto start = replay_knowledge_log(prefix);
    LAPILLI_CHECK(start && start->nodes.size() == 3 && start->edges.size() == 1);
    const auto* symbol = start->nodes.get("code:a");
    LAPILLI_CHECK(symbol && symbol->aliases && symbol->revision.source_range);
    LAPILLI_CHECK_EQ(symbol->aliases->at(1), "旧");
    LAPILLI_CHECK_EQ(symbol->revision.source_range->end_line, 7U);
}

void check_derived_set(std::string_view prefix) {
    const auto next = replay_knowledge_log(prefix);
    LAPILLI_CHECK(next && next->nodes.has("s") && next->edges.has("activate"));
    LAPILLI_CHECK(next->nodes.get("s")->data && next->edges.get("activate")->evidence);
    LAPILLI_CHECK_EQ(next->nodes.get("s")->data->at("derivedOwner"), "owner:図");
    LAPILLI_CHECK_EQ(next->edges.get("activate")->evidence->at("score"), 0.125);
    LAPILLI_CHECK_EQ(next->edges.get("activate")->evidence->at("derivedOwner"), "owner:図");
    const auto& set = std::get<ReplaceDerivedSet>(next->transactions.at(1).operations.at(0));
    LAPILLI_CHECK(!set.nodes.at(0).data);
}

void check_final_graph(std::string_view bytes) {
    const auto final = replay_knowledge_log(bytes);
    LAPILLI_CHECK(final && final->edges.empty());
    const std::vector<std::string> keys{"child", "code:a", "s2"};
    LAPILLI_CHECK_EQ(final->nodes.keys(), keys);
    LAPILLI_CHECK(final->nodes.get("child")->aliases);
    LAPILLI_CHECK(final->nodes.get("child")->aliases->empty());
    LAPILLI_CHECK_EQ(final->head.value(), final->transactions.at(2).transaction_hash);
}

constexpr auto kChain = "hash chain, ordered graph, replacing derived sets and removals";
LAPILLI_TEST(kChain) {
    const auto empty = replay_knowledge_log("");
    LAPILLI_CHECK(empty && !empty->head && empty->transactions.empty());
    const auto bytes = cases::read_bytes("transactions.jsonl");
    const auto first = bytes.find('\n') + 1;
    const auto second = bytes.find('\n', first) + 1;
    check_initial_symbols(bytes.substr(0, first));
    check_derived_set(bytes.substr(0, second));
    check_final_graph(bytes);
}

constexpr auto kRelations = "round trip all nine node kinds and eighteen typed relations";
LAPILLI_TEST(kRelations) {
    const auto bytes = cases::node_fixture().at("relations").get<std::string>();
    const auto graph = replay_knowledge_log(bytes);
    LAPILLI_CHECK(graph);
    LAPILLI_CHECK_EQ(graph->nodes.size(), 11U);
    LAPILLI_CHECK_EQ(graph->edges.size(), 18U);
    const auto& record = graph->transactions.at(0);
    const auto encoded = canonical_json(detail::transaction_record(record));
    LAPILLI_CHECK(encoded && *encoded + "\n" == bytes);
    const auto materialized = materialize_transaction(record, std::nullopt);
    LAPILLI_CHECK(materialized);
    LAPILLI_CHECK_EQ(materialized->transaction_hash, record.transaction_hash);
}

constexpr auto kDiagnostics = "match Node diagnostics for malformed chains and graph violations";
LAPILLI_TEST(kDiagnostics) {
    const auto fixtures = cases::node_fixture();
    for (const auto& entry : fixtures.at("errors")) {
        const auto result = replay_knowledge_log(entry.at("text").get<std::string>());
        LAPILLI_CHECK(!result);
        LAPILLI_CHECK_EQ(result.error().message, entry.at("message").get<std::string>());
    }
}

void check_rejections(const std::string& path, const KnowledgeTransaction& draft,
                      const std::string& head) {
    const auto old = cases::read_bytes(lapilli::fs::from_utf8(path));
    auto conflict = write_knowledge_transaction(path, draft, std::nullopt);
    LAPILLI_CHECK(!conflict && conflict.error().conflict);
    LAPILLI_CHECK_EQ(conflict.error().code, KnowledgeError::HeadConflict);
    LAPILLI_CHECK(!conflict.error().conflict->expected_head);
    LAPILLI_CHECK_EQ(conflict.error().conflict->actual_head.value(), head);
    LAPILLI_CHECK_EQ(KnowledgeHeadConflictError::kStatusCode, 409);
    auto invalid = draft;
    invalid.operations.emplace_back(RemoveNode{"child"});
    auto rejected = write_knowledge_transaction(path, invalid, head);
    LAPILLI_CHECK(!rejected && rejected.error().code == KnowledgeError::InvalidGraph);
    LAPILLI_CHECK_EQ(cases::read_bytes(lapilli::fs::from_utf8(path)), old);
}

void check_foreign_lock(const std::string& path, const KnowledgeTransaction& draft,
                        const std::string& head) {
    const auto lock = lapilli::fs::from_utf8(path + ".lock");
    lapilli::fs::write_file(lock, "busy");
    const auto busy = write_knowledge_transaction(path, draft, head);
    LAPILLI_CHECK(!busy && busy.error().code == KnowledgeError::Conflict);
    LAPILLI_CHECK_EQ(cases::read_bytes(lock), "busy");
    LAPILLI_CHECK(std::filesystem::remove(lock));
}

void check_competing_writers(const std::string& path, const KnowledgeTransaction& draft,
                             const std::string& head) {
    const auto append = [&path, &draft, &head] {
        return write_knowledge_transaction(path, draft, head);
    };
    auto race = std::async(std::launch::async, append);
    const auto local = append();
    const auto remote = race.get();
    LAPILLI_CHECK(local.has_value() != remote.has_value());
    LAPILLI_CHECK_EQ((local ? remote : local).error().code, KnowledgeError::HeadConflict);
    const auto replayed = replay_knowledge_log(cases::read_bytes(lapilli::fs::from_utf8(path)));
    LAPILLI_CHECK(replayed && replayed->transactions.size() == 2);
    LAPILLI_CHECK(!std::filesystem::exists(lapilli::fs::from_utf8(path + ".lock")));
}

constexpr auto kRollback = "conflicts, invalid candidates and competing writers preserve log bytes";
LAPILLI_TEST(kRollback) {
    const cases::Directory temp;
    const auto path = lapilli::fs::to_utf8(temp.scratch_path() / "logs" / "p.knowledge.jsonl");
    const auto state = replay_knowledge_log(cases::read_bytes("transactions.jsonl"));
    LAPILLI_CHECK(state);
    const auto& drafts = state->transactions;
    const auto first = write_knowledge_transaction(path, drafts.at(0), std::nullopt);
    LAPILLI_CHECK(first);
    check_rejections(path, drafts.at(1), first->transaction_hash);
    check_foreign_lock(path, drafts.at(1), first->transaction_hash);
    check_competing_writers(path, drafts.at(1), first->transaction_hash);
}

constexpr auto kBadNumber = "nonfinite revisions are rejected before computing a transaction hash";
LAPILLI_TEST(kBadNumber) {
    KnowledgeTransactionDraft draft;
    draft.source_revisions = {{"score", std::numeric_limits<double>::infinity()}};
    const auto result = materialize_transaction(draft, std::nullopt);
    LAPILLI_CHECK(!result);
    LAPILLI_CHECK_EQ(result.error().code, KnowledgeError::InvalidInput);
}
} // namespace
} // namespace anatomia::knowledge
