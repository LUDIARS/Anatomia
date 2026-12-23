#include "../fs/test_tree.hpp"
#include "cache/cost_estimate.hpp"
#include "cache/instrumented.hpp"
#include "cache/session_context.hpp"
#include "reference.hpp"

#include <lapilli/test/check.hpp>

#include <stdexcept>
#include <thread>

namespace anatomia::cache::test {
namespace {
LAPILLI_TEST(
    "only reads are counted, cached null hits and a dynamic session is resolved per call") {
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

LAPILLI_TEST("session attribution is isolated between workers sharing a transcript") {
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

LAPILLI_TEST(
    "null and failed transcripts are silent, damaged lines are skipped without a byte ceiling") {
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

LAPILLI_TEST(
    "JS index ordering, UTF-16 padding, pricing overrides and per-session totals match Node") {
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
