#include "cases.hpp"
#include "knowledge/log.hpp"

namespace anatomia::knowledge {
namespace {
constexpr auto kInterop = "append to a Node log and originate a native log in the test workspace";
LAPILLI_TEST(kInterop) {
    // CMake provides a private working directory. interop.mjs repeats this test with live Node
    // writes.
    const auto reference = cases::read_bytes("transactions.jsonl");
    const auto state = replay_knowledge_log(reference);
    LAPILLI_CHECK(state);
    LAPILLI_CHECK_EQ(state->transactions.size(), 3U);
    const auto& entries = state->transactions;
    const auto first = reference.substr(0, reference.find('\n') + 1);
    const auto second = reference.substr(0, reference.find('\n', first.size()) + 1);
    lapilli::fs::write_file_atomic("native-first.jsonl", "");
    auto native = write_knowledge_transaction("native-first.jsonl", entries.at(0), std::nullopt);
    LAPILLI_CHECK(native);
    LAPILLI_CHECK_EQ(cases::read_bytes("native-first.jsonl"), first);
    LAPILLI_CHECK_EQ(native->transaction_hash, entries.at(0).transaction_hash);

    lapilli::fs::write_file_atomic("mixed.jsonl", first);
    auto appended =
        write_knowledge_transaction("mixed.jsonl", entries.at(1), native->transaction_hash);
    LAPILLI_CHECK(appended);
    LAPILLI_CHECK_EQ(cases::read_bytes("mixed.jsonl"), second);
    LAPILLI_CHECK_EQ(appended->transaction_hash, entries.at(1).transaction_hash);
    auto final =
        write_knowledge_transaction("mixed.jsonl", entries.at(2), appended->transaction_hash);
    LAPILLI_CHECK(final);
    LAPILLI_CHECK_EQ(cases::read_bytes("mixed.jsonl"), reference);
    LAPILLI_CHECK_EQ(final->transaction_hash, state->head.value());
}
} // namespace
} // namespace anatomia::knowledge
