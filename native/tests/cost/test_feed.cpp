#include "../obs/support.hpp"
#include "cost/feed.hpp"

#include <lapilli/test/check.hpp>

#include <thread>

namespace cost = anatomia::cost;
namespace fixture = anatomia::obs::test;
namespace {
cost::CostFeedEntry entry(std::string_view session, double amount = 0.01) {
    return {{"ts", 1},
            {"service", "discutere"},
            {"sessionId", session},
            {"calls", 1},
            {"inputTokens", 10},
            {"outputTokens", 4},
            {"cacheReadTokens", 100},
            {"cacheCreationTokens", 20},
            {"costUsd", amount}};
}
} // namespace

constexpr auto kSnapshotOrder = "memory snapshots are independent and ordered";
LAPILLI_TEST(kSnapshotOrder) {
    const auto feed = cost::create_memory_cost_feed();
    feed->record(entry("A"));
    auto copy = feed->read();
    copy.front()["sessionId"] = "not stored";
    feed->record(entry("B"));
    feed->flush();
    const auto rows = feed->read();
    LAPILLI_CHECK_EQ(rows.size(), 2U);
    LAPILLI_CHECK_EQ(rows[0], entry("A"));
    LAPILLI_CHECK_EQ(rows[1], entry("B"));
}

constexpr auto kJsonLines = "JSONL appends interoperate across handles and skip malformed lines";
LAPILLI_TEST(kJsonLines) {
    const fixture::Scratch dir;
    const auto path = dir.root / "cost.jsonl";
    LAPILLI_CHECK(cost::read_cost_entries(path).empty());
    LAPILLI_CHECK(cost::read_cost_entries(dir.root).empty());
    const auto feed = cost::create_jsonl_cost_feed(path);
    feed->record(entry("A", 0.02));
    feed->flush();
    LAPILLI_CHECK_EQ(lapilli::fs::read_file_or_throw(path, 1024),
                     lapilli::json::stringify(entry("A", 0.02)) + "\n");
    lapilli::fs::append_file(path,
                             "\r\n{ not json\nnull\n{\"service\":\"x\"}\n"
                             "{\"sessionId\":0,\"service\":\"x\"}\r\n");
    const auto other = cost::create_jsonl_cost_feed(path);
    other->record(entry("B", 0.03));
    other->flush();
    lapilli::fs::append_file(path, " {\"service\":\"x\",\"sessionId\":\"minimal\"} ");
    const auto rows = feed->read();
    LAPILLI_CHECK_EQ(rows.size(), 3U);
    LAPILLI_CHECK_EQ(rows[1], entry("B", 0.03));
    LAPILLI_CHECK_EQ(rows[2].at("sessionId"), "minimal");
    const auto missing = dir.root / "missing" / "cost.jsonl";
    cost::create_jsonl_cost_feed(missing)->record(entry("C"));
    LAPILLI_CHECK(!std::filesystem::exists(missing.parent_path()));
}

constexpr auto kCostLog = "ANATOMIA_COST_LOG is trimmed and re-read only after reset";
LAPILLI_TEST(kCostLog) {
    const fixture::Scratch dir;
    const auto path = dir.root / "env.jsonl";
    fixture::set_env("ANATOMIA_COST_LOG", " \t");
    cost::reset_cost_feed();
    const auto memory = cost::get_cost_feed();
    memory->record(entry("memory"));
    fixture::set_env("ANATOMIA_COST_LOG", " " + lapilli::fs::to_utf8(path) + " ");
    LAPILLI_CHECK_EQ(cost::get_cost_feed(), memory);
    cost::reset_cost_feed();
    const auto file = cost::get_cost_feed();
    file->record(entry("file"));
    file->flush();
    LAPILLI_CHECK_EQ(cost::read_cost_entries(path).at(0), entry("file"));
    LAPILLI_CHECK_EQ(memory->read().at(0), entry("memory"));
    cost::reset_cost_feed();
}

constexpr auto kParallelWriters = "parallel writers append complete rows";
LAPILLI_TEST(kParallelWriters) {
    const fixture::Scratch dir;
    const auto feed = cost::create_jsonl_cost_feed(dir.root / "parallel.jsonl");
    const auto write = [feed](std::string session) {
        for (int i = 0; i < 30; ++i) feed->record(entry(session));
    };
    std::jthread first(write, "A");
    std::jthread second(write, "B");
    first.join();
    second.join();
    feed->flush();
    LAPILLI_CHECK_EQ(feed->read().size(), 60U);
}
