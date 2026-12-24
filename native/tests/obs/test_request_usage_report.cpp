#include "obs/request_usage.hpp"
#include "obs/request_usage_report.hpp"
#include "support.hpp"

#include <lapilli/test/check.hpp>

namespace obs = anatomia::obs;
using lapilli::json::stringify;

constexpr auto kUtcRange = "strict UTC dates and inclusive range errors match Node";
LAPILLI_TEST(kUtcRange) {
    const auto golden = obs::test::reference();
    for (const auto& item : golden.at("ranges")) {
        const auto days =
            obs::usage_days(item.at(0).get<std::string>(), item.at(1).get<std::string>());
        if (days)
            LAPILLI_CHECK_EQ(lapilli::Json(*days), item.at(2));
        else
            LAPILLI_CHECK_EQ(obs::to_string(days.error()), item.at(2).get<std::string>());
    }
    const auto month = obs::usage_days("2026-01-01", "2026-01-31");
    LAPILLI_CHECK(month && month->size() == 31);
    LAPILLI_CHECK(!obs::usage_days("2026-2-01", "2026-02-01"));
}

constexpr auto kCompletedCalls =
    "aggregate retained completed calls only, with stable ties and no extra keys";
LAPILLI_TEST(kCompletedCalls) {
    const auto golden = obs::test::reference();
    obs::UsageTotals totals;
    for (const auto& line : golden.at("lines")) totals.add(line.get<std::string>());
    const auto result = stringify(totals.snapshot());
    LAPILLI_CHECK_EQ(result, stringify(golden.at("usage")));
    LAPILLI_CHECK(result.find("secret") == std::string::npos);
}

constexpr auto kGroupLimit = "1000 distinct groups cap, existing groups continue to count";
LAPILLI_TEST(kGroupLimit) {
    obs::UsageTotals totals;
    const auto add = [&](int index) {
        totals.add(stringify({{"msg", obs::kRequestEvent},
                              {"ctx",
                               {{"transport", "cli"},
                                {"operation", "op" + std::to_string(index)},
                                {"caller", "unknown"},
                                {"status", 200},
                                {"duration_ms", 1}}}}));
    };
    for (int i = 0; i <= 1000; ++i) add(i);
    const auto capped = totals.snapshot();
    LAPILLI_CHECK_EQ(capped.at("total"), 1000);
    LAPILLI_CHECK_EQ(capped.at("truncated"), true);
    add(999);
    const auto continued = totals.snapshot();
    LAPILLI_CHECK_EQ(continued.at("total"), 1001);
    LAPILLI_CHECK_EQ(continued.at("groups").at(0).at("operation"), "op999");
}

constexpr auto kStreamLines =
    "stream reports count CR, LF, and CRLF, reject traversal and skip only missing files";
LAPILLI_TEST(kStreamLines) {
    const obs::test::Scratch scratch;
    const auto root = scratch.root / "anatomia";
    const auto line = obs::test::reference().at("lines").at(0).get<std::string>();
    const std::vector<std::string> days{"2026-09-01", "2026-09-02", "2026-09-03"};
    lapilli::fs::write_file(root / "2026-09-01.jsonl", line + "\r" + line + "\r\nbroken\n" + line);
    lapilli::fs::write_file(root / "2026-09-03.jsonl", std::string(100000, '\n') + line);
    const auto report = obs::read_usage_report(days, scratch.root);
    LAPILLI_CHECK(report);
    LAPILLI_CHECK_EQ(report->at("total"), 3);
    LAPILLI_CHECK_EQ(report->at("malformedLines"), 1);
    LAPILLI_CHECK_EQ(report->at("truncated"), true);
    LAPILLI_CHECK_EQ(report->at("requestedDays"), lapilli::Json(days));
    LAPILLI_CHECK_EQ(report->at("availableDays"), lapilli::Json::array({days[0], days[2]}));
    LAPILLI_CHECK_EQ(report->at("coverage"), "retained completed-call events only");
    const std::vector<std::string> invalid{"../secret"};
    LAPILLI_CHECK(!obs::read_usage_report(invalid, scratch.root));
    LAPILLI_CHECK(std::filesystem::create_directory(root / "2026-09-02.jsonl"));
    LAPILLI_CHECK(!obs::read_usage_report(days, scratch.root));
}
