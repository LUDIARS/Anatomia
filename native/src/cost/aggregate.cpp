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

std::vector<CostAgg> ranked(Groups& groups) {
    std::vector<CostAgg> result;
    result.reserve(groups.size());
    for (auto& [key, group] : groups) result.push_back(std::move(group.agg));
    // Ties retain first appearance. Missing counters on legacy rows become
    // NaN, serialized as null. Normalize them so the ordering stays strict.
    const auto rank = [](double n) { return std::isnan(n) ? 0.0 : n; };
    std::stable_sort(result.begin(), result.end(), [rank](const CostAgg& a, const CostAgg& b) {
        if (rank(a.cost_usd) != rank(b.cost_usd)) return rank(a.cost_usd) > rank(b.cost_usd);
        return rank(a.calls) > rank(b.calls);
    });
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
