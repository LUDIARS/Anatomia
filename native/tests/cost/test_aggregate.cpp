#include "../obs/support.hpp"
#include "cost/aggregate.hpp"

#include <lapilli/test/check.hpp>

namespace cost = anatomia::cost;
using lapilli::json::stringify;

constexpr auto kReports =
    "empty and populated reports preserve Node number formatting and key order";
LAPILLI_TEST(kReports) {
    const auto golden = anatomia::obs::test::reference();
    const auto rows = golden.at("entries").get<std::vector<cost::CostFeedEntry>>();
    LAPILLI_CHECK_EQ(stringify(cost::aggregate_cost_feed({})), stringify(golden.at("empty")));
    LAPILLI_CHECK_EQ(stringify(cost::aggregate_cost_feed(rows)), stringify(golden.at("aggregate")));
}

constexpr auto kDeduplication =
    "cumulative summaries deduplicate by model and backend, keeping distinct sessions";
LAPILLI_TEST(kDeduplication) {
    const auto golden = anatomia::obs::test::reference();
    auto rows = golden.at("entries").get<std::vector<cost::CostFeedEntry>>();
    rows.resize(4);
    const auto report = cost::aggregate_cost_feed(rows);
    LAPILLI_CHECK_EQ(report.total.calls, 5);
    LAPILLI_CHECK_EQ(report.total.sessions, 1U);
    LAPILLI_CHECK_EQ(report.total.input_tokens, 20);
    LAPILLI_CHECK_EQ(report.total.cache_creation_tokens, 40);
    LAPILLI_CHECK_EQ(report.by_model.size(), 1U);
    LAPILLI_CHECK_EQ(report.by_service.size(), 1U);
    LAPILLI_CHECK_EQ(report.updated_at.value(), 12);
    rows.back()["ts"] = 24;
    LAPILLI_CHECK_EQ(cost::aggregate_cost_feed(rows).updated_at.value(), 24);
}
