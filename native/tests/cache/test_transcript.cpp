#include "../fs/test_tree.hpp"
#include "cache/cost_estimate.hpp"
#include "cache/instrumented.hpp"
#include "cache/session_context.hpp"
#include "core/analyze.hpp"
#include "reference.hpp"

#include <lapilli/test/check.hpp>

#include <concepts>
#include <stdexcept>
#include <thread>

namespace anatomia::cache::test {
namespace {
static_assert(std::same_as<decltype(create_null_transcript()), std::shared_ptr<ICacheTranscript>>);

constexpr auto kReadCounters =
    "only reads are counted, cached null hits and a dynamic session is resolved per call";
LAPILLI_TEST(kReadCounters) {
    const fs::test::TestTree home;
    const auto path = lapilli::fs::to_utf8(home.file("history.jsonl"));
    const auto config = resolve_transcript(
        {{"ANATOMIA_CACHE_LOG", " " + path + " "}, {"ANATOMIA_SESSION_ID", " base "}});
    LAPILLI_CHECK(config.enabled);
    LAPILLI_CHECK_EQ(config.session, "base");
    auto counters = create_counters();
    const auto observed =
        instrument_store(create_memory_store(),
                         {.ns = "card",
                          .transcript = config.transcript,
                          .session = [&] { return current_session().value_or(config.session); },
                          .model = "m",
                          .counters = counters});
    LAPILLI_CHECK_EQ(hit_rate(*counters), 0.0);
    LAPILLI_CHECK(!observed.store->get("k"));
    LAPILLI_CHECK(observed.store->set("k", nullptr));
    run_with_session(" first ", [&] {
        run_with_session(" ", [&] { LAPILLI_CHECK(observed.store->get("k").value().is_null()); });
        LAPILLI_CHECK_THROWS_AS(
            run_with_session("second", [] { throw std::runtime_error("exit"); }),
            std::runtime_error);
        LAPILLI_CHECK_EQ(current_session().value(), "first");
    });
    LAPILLI_CHECK(!current_session());
    config.transcript->flush();
    const auto events = read_events(path);
    LAPILLI_CHECK_EQ(events.size(), 2U);
    LAPILLI_CHECK_EQ(events[0].at("session"), "base");
    LAPILLI_CHECK_EQ(events[1].at("session"), "first");
    LAPILLI_CHECK_EQ(events[1].at("model"), "m");
    LAPILLI_CHECK_EQ(counters->gets.load(), 2U);
    LAPILLI_CHECK_EQ(counters->misses.load(), 1U);
    LAPILLI_CHECK_EQ(hit_rate(*observed.counters), 0.5);
}

constexpr auto kSessionIsolation =
    "session attribution is isolated between workers sharing a transcript";
LAPILLI_TEST(kSessionIsolation) {
    const fs::test::TestTree home;
    const auto path = lapilli::fs::to_utf8(home.file("log"));
    const auto sink = create_jsonl_transcript(path);
    const auto worker = [&](const std::string& id) {
        run_with_session(id, [&] {
            for (int i = 0; i < 20; ++i)
                sink->record({{"kind", "get"},
                              {"session", current_session().value_or("")},
                              {"ns", id},
                              {"hit", true}});
        });
    };
    std::jthread one(worker, "one");
    std::jthread two(worker, "two");
    one.join();
    two.join();
    sink->flush();
    const auto events = read_events(path);
    LAPILLI_CHECK_EQ(events.size(), 40U);
    for (const auto& event : events) LAPILLI_CHECK_EQ(event.at("session"), event.at("ns"));
}

constexpr auto kFailedTranscripts =
    "null and failed transcripts are silent, damaged lines are skipped without a byte ceiling";
LAPILLI_TEST(kFailedTranscripts) {
    const fs::test::TestTree home;
    const auto config = resolve_transcript({{"ANATOMIA_CACHE_LOG", "  "}});
    LAPILLI_CHECK(!config.enabled);
    LAPILLI_CHECK(config.session.find('-') != std::string::npos);
    const CacheEvent event = {{"kind", "get"},
                              {"ns", "card"},
                              {"hit", true},
                              {"session", "ab"},
                              {"key", std::string(1'100'000, 'x')}};
    config.transcript->record(event);
    config.transcript->flush();
    const auto missing = lapilli::fs::to_utf8(home.file("missing/log"));
    create_jsonl_transcript(missing)->record(event);
    LAPILLI_CHECK(read_events(missing).empty());
    home.write("log", "\r\n{bad\nnull\n{\"kind\":\"other\"}\n\xEF\xBB\xBF" +
                          lapilli::json::stringify(event) + "\r\n");
    const auto events = read_events(lapilli::fs::to_utf8(home.file("log")));
    LAPILLI_CHECK_EQ(events.size(), 1U);
    LAPILLI_CHECK_EQ(events.front(), event);
}

constexpr auto kDamagedRows =
    "JSONL skips only the damaged row and still trims a BOM before parsing";
LAPILLI_TEST(kDamagedRows) {
    const fs::test::TestTree home;
    const auto damaged = std::string(R"({"kind":"get"})") + '\0' + "ignored\r\n";
    home.write("log", std::string("{\"kind\":\"get\"}\n") + damaged + "\xEF\xBB\xBF" +
                          R"({"kind":"llm","key":"a\u0000b","meta":{"name":0,"1":1}})" + "\r\n");
    const auto events = read_events(lapilli::fs::to_utf8(home.file("log")));
    LAPILLI_CHECK_EQ(events.size(), 2U);
    LAPILLI_CHECK_EQ(events.front().at("kind"), "get");
    LAPILLI_CHECK_EQ(lapilli::json::stringify(events.back()),
                     R"({"kind":"llm","key":"a\u0000b","meta":{"1":1,"name":0}})");
}

constexpr auto kSplitEvents =
    "JSONL retains split UTF-16 units, omits malformed rows and appends one line";
LAPILLI_TEST(kSplitEvents) {
    const fs::test::TestTree home;
    home.write("log", R"({"kind":"get","session":"朝\ud83c","\ud800":"\u0000"})"
                      "\n"
                      R"({"kind":"get","session":"\ud83c\q"})"
                      "\n"
                      R"({"kind":"get","session":"\ud83c\udf31"})");
    const auto path = lapilli::fs::to_utf8(home.file("log"));
    static_assert(noexcept(read_event_values(std::string_view{})));
    const auto missing = read_event_values(lapilli::fs::to_utf8(home.file("missing")));
    LAPILLI_CHECK(!missing && missing.error() == CacheError::ReadError);
    const auto rows = read_event_values(path);
    LAPILLI_CHECK(rows);
    const auto& events = *rows;
    LAPILLI_CHECK_EQ(events.size(), 2U);
    const auto session = events.front().member(u"session");
    LAPILLI_CHECK(session &&
                  session->text() == std::u16string(u"朝") + static_cast<char16_t>(0xd83c));
    const auto ordinary = read_events(path);
    LAPILLI_CHECK_EQ(ordinary.size(), 1U);
    LAPILLI_CHECK_EQ(ordinary.front().at("session"), "🌱");
    const auto dest = lapilli::fs::to_utf8(home.file("copy"));
    const auto sink = create_jsonl_transcript(dest);
    sink->record_value(events.front());
    sink->flush();
    LAPILLI_CHECK_EQ(lapilli::fs::read_file_or_throw(home.file("copy"), lapilli::unlimited),
                     events.front().stringify() + "\n");
    const auto copy = read_event_values(dest);
    LAPILLI_CHECK(copy);
    LAPILLI_CHECK_EQ(copy->size(), 1U);
    LAPILLI_CHECK_EQ(copy->front().stringify(), events.front().stringify());
}

constexpr auto kSessionLabels =
    "split session labels stay distinct through aggregation and JSON output";
LAPILLI_TEST(kSessionLabels) {
    const fs::test::TestTree home;
    home.write("sessions",
               R"({"kind":"get","ns":"card","session":"朝\ud83c","hit":true})"
               "\n"
               R"({"kind":"get","ns":"card","session":"朝�","hit":false})"
               "\n"
               R"({"kind":"get","ns":"analysis","session":"朝\u0000d83c","hit":false})"
               "\n"
               R"({"kind":"get","ns":"card","session":"朝\u0000d83c","key":"\ud83c","hit":true})"
               "\n"
               R"({"kind":"get","ns":"phase","session":"朝\\ud83c","hit":false})");
    const auto rows = read_event_values(lapilli::fs::to_utf8(home.file("sessions")));
    LAPILLI_CHECK(rows && rows->size() == 5U);
    const auto output = CacheStatsReport::format_transcript(*rows, {}, true);
    LAPILLI_CHECK(output);
    const auto report = CacheValue::parse(*output, {});
    LAPILLI_CHECK(report);
    const auto sessions = report->member(u"bySession");
    LAPILLI_CHECK(sessions);
    const auto split = std::u16string(u"朝") + static_cast<char16_t>(0xd83c);
    const auto nul = std::u16string(u"朝") + u'\0' + u"d83c";
    const std::vector<std::u16string> keys{split, u"朝�", nul, u"朝\\ud83c"};
    LAPILLI_CHECK_EQ(sessions->keys(), keys);
    const auto tallies = sessions->member(nul);
    LAPILLI_CHECK(tallies);
    const auto combined = tallies->as_json();
    LAPILLI_CHECK(combined && combined->at("gets") == 2);
    const auto first = sessions->member(split);
    LAPILLI_CHECK(first);
    const auto single = first->as_json();
    LAPILLI_CHECK(single && single->at("hits") == 1);
}

constexpr auto kTypedCounters =
    "typed reads account for a miss, split string hit and null hit exactly once";
LAPILLI_TEST(kTypedCounters) {
    const fs::test::TestTree home;
    const auto path = lapilli::fs::to_utf8(home.file("log"));
    auto sink = create_jsonl_transcript(path);
    const auto measured = instrument_store(create_memory_store(), {.ns = "card",
                                                                   .transcript = sink,
                                                                   .session = "m",
                                                                   .model = std::nullopt,
                                                                   .counters = nullptr});
    const auto value = CacheValue::parse(R"("\ud800")", {});
    LAPILLI_CHECK(value);
    LAPILLI_CHECK(!measured.store->get_value("k"));
    LAPILLI_CHECK(measured.store->set_value("k", *value));
    LAPILLI_CHECK(measured.store->get_value("k"));
    LAPILLI_CHECK(measured.store->set("k", nullptr));
    LAPILLI_CHECK(measured.store->get_value("k"));
    LAPILLI_CHECK_EQ(measured.counters->gets.load(), 3U);
    LAPILLI_CHECK_EQ(measured.counters->hits.load(), 2U);
    LAPILLI_CHECK_EQ(measured.counters->misses.load(), 1U);
    sink->flush();
    const auto rows = read_events(path);
    LAPILLI_CHECK_EQ(rows.size(), 3U);
    LAPILLI_CHECK(!rows.at(0).at("hit").get<bool>());
    LAPILLI_CHECK(rows.at(1).at("hit").get<bool>());
    LAPILLI_CHECK(rows.at(2).at("hit").get<bool>());
}

constexpr auto kReportFormatting =
    "JS index ordering, UTF-16 padding, pricing overrides and per-session totals match Node";
LAPILLI_TEST(kReportFormatting) {
    const auto sample = reference().at("stats");
    lapilli::process::EnvList env;
    for (const auto& [k, v] : sample.at("env").items()) env.emplace_back(k, v.get<std::string>());
    const auto params = resolve_cost_params(env);
    const auto report = aggregate(sample.at("events").get<std::vector<CacheEvent>>());
    const auto cost = estimate_cost(report, {}, params);
    LAPILLI_CHECK(cost);
    auto data = report_json(report);
    data["cost"] = cost_json(cost);
    LAPILLI_CHECK_EQ(lapilli::json::stringify(data, 2), sample.at("json").get<std::string>());
    LAPILLI_CHECK_EQ(format_report(report) + "\n\n" + format_cost(*cost, params),
                     sample.at("text").get<std::string>());
    LAPILLI_CHECK_EQ(cost_json(estimate_cost(report, "30", params)), sample.at("sessionCost"));
    LAPILLI_CHECK(!estimate_cost(report, "absent", params));
    LAPILLI_CHECK(!estimate_cost(aggregate({}), {}, params));
}
} // namespace
} // namespace anatomia::cache::test
