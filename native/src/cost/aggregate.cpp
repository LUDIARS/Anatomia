#include "cost/aggregate.hpp"

#include <lapilli/ordered.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <set>
#include <utility>

namespace anatomia::cost {
namespace {

std::string label(const CostFeedEntry& entry, const char* key, const char* fallback = "") {
    const auto it = entry.find(key);
    return it != entry.end() && it->is_string() ? it->get<std::string>() : fallback;
}

double number(const CostFeedEntry& entry, const char* key) {
    const auto it = entry.find(key);
    if (it == entry.end()) return std::numeric_limits<double>::quiet_NaN();
    return it->is_null() ? 0 : lapilli::json::js_number_value(*it);
}

struct Group {
    CostAgg agg;
    std::set<std::string> sessions;

    void add(const CostFeedEntry& entry) {
        agg.calls += number(entry, "calls");
        agg.input_tokens += number(entry, "inputTokens");
        agg.output_tokens += number(entry, "outputTokens");
        agg.cache_read_tokens += number(entry, "cacheReadTokens");
        agg.cache_creation_tokens += number(entry, "cacheCreationTokens");
        agg.cost_usd += number(entry, "costUsd");
        sessions.insert(label(entry, "service") + '\0' + label(entry, "sessionId"));
        agg.sessions = sessions.size();
    }
};

using Groups = lapilli::OrderedMap<std::string, Group>;

void add_to(Groups& groups, const std::string& key, const CostFeedEntry& entry) {
    if (!groups.has(key)) groups.set(key, Group{.agg = {.key = key}, .sessions = {}});
    groups.get(key)->add(entry);
}

// The comparator of the ranking: cost first, then calls, largest first. A legacy row without a
// counter makes the sum NaN, which a JavaScript sort reads as a tie.
double order(const CostAgg& a, const CostAgg& b) {
    const auto by_cost = b.cost_usd - a.cost_usd;
    if (by_cost != 0 && !std::isnan(by_cost)) return by_cost;
    const auto by_calls = b.calls - a.calls;
    return std::isnan(by_calls) ? 0 : by_calls;
}

// Ties with NaN are not transitive, so the result depends on the algorithm. These are the steps
// of V8 for up to 31 rows: keep the leading run, then insert the others by binary search. Without
// NaN any length has one stable order.
void rank_like_v8(std::vector<CostAgg>& rows) {
    if (rows.size() < 2) return;
    const bool descending = order(rows.at(1), rows.at(0)) < 0;
    std::size_t run = 2;
    while (run < rows.size() && (order(rows.at(run), rows.at(run - 1)) < 0) == descending) ++run;
    const auto begin = rows.begin();
    if (descending) std::reverse(begin, begin + static_cast<std::ptrdiff_t>(run));
    for (; run < rows.size(); ++run) {
        const auto pivot = begin + static_cast<std::ptrdiff_t>(run);
        const auto place = std::upper_bound(
            begin, pivot, *pivot, [](const auto& a, const auto& b) { return order(a, b) < 0; });
        std::rotate(place, pivot, pivot + 1);
    }
}

std::vector<CostAgg> ranked(Groups& groups) {
    std::vector<CostAgg> result;
    result.reserve(groups.size());
    for (auto& [key, group] : groups) result.push_back(std::move(group.agg));
    rank_like_v8(result);
    return result;
}
} // namespace

// Services republish cumulative figures. Replacing the previous index keeps
// the original group order for ties and avoids charging earlier snapshots twice.
CostFeedReport aggregate_cost_feed(std::span<const CostFeedEntry> entries) {
    CostFeedReport report;
    lapilli::OrderedMap<std::string, std::size_t> latest;
    for (std::size_t i = 0; i < entries.size(); ++i) {
        const auto& entry = entries[i];
        const auto key = label(entry, "service") + '\0' + label(entry, "sessionId") + '\0' +
                         label(entry, "model") + '\0' + label(entry, "backend");
        const auto ts = number(entry, "ts");
        const auto previous = latest.get(key);
        if (!previous || ts >= number(entries[*previous], "ts")) latest.set(key, i);
        if (!report.updated_at || ts > *report.updated_at || std::isnan(ts)) report.updated_at = ts;
    }

    Group total{.agg = {.key = "(total)"}, .sessions = {}};
    Groups services;
    Groups models;
    for (const auto& [key, index] : latest) {
        const auto& entry = entries[index];
        total.add(entry);
        add_to(services, label(entry, "service"), entry);
        add_to(models, label(entry, "model", "(unknown)"), entry);
    }
    report.total = std::move(total.agg);
    report.by_service = ranked(services);
    report.by_model = ranked(models);
    return report;
}

void to_json(lapilli::Json& value, const CostAgg& agg) {
    value = {{"key", agg.key},
             {"sessions", agg.sessions},
             {"calls", agg.calls},
             {"inputTokens", agg.input_tokens},
             {"outputTokens", agg.output_tokens},
             {"cacheReadTokens", agg.cache_read_tokens},
             {"cacheCreationTokens", agg.cache_creation_tokens},
             {"costUsd", agg.cost_usd}};
}

void to_json(lapilli::Json& value, const CostFeedReport& report) {
    value = {{"total", report.total},
             {"byService", report.by_service},
             {"byModel", report.by_model},
             {"updatedAt",
              report.updated_at ? lapilli::Json(*report.updated_at) : lapilli::Json(nullptr)}};
}

} // namespace anatomia::cost
