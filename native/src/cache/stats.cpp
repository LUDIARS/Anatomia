#include "stats.hpp"

#include "json_order.hpp"

#include <lapilli/js_math.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <limits>

namespace anatomia::cache {
namespace {
using lapilli::Json;
using lapilli::json::number_to_js_string;

void bump(HitTally& tally, bool hit) {
    ++tally.gets;
    if (hit)
        ++tally.hits;
    else
        ++tally.misses;
    tally.hit_rate = tally.hits / tally.gets;
}

void bump(Tallies& tallies, const std::string& key, bool hit) {
    if (!tallies.has(key)) tallies.set(key, {});
    bump(*tallies.get(key), hit);
}

std::string label(const Json& event, const std::string& key) {
    const auto found = event.find(key);
    if (found == event.end()) return "undefined";
    return found->is_string() ? found->get<std::string>() : lapilli::json::stringify(*found);
}

double token_count(const Json& usage, const std::string& key) {
    const auto found = usage.find(key);
    if (found == usage.end()) return std::numeric_limits<double>::quiet_NaN();
    return lapilli::json::js_number_value(*found);
}

Json tally_json(const HitTally& tally) {
    return {{"gets", tally.gets},
            {"hits", tally.hits},
            {"misses", tally.misses},
            {"hitRate", tally.hit_rate}};
}

Json group_json(const Tallies& group) {
    auto data = Json::object();
    for (const auto& [key, tally] : group) data[key] = tally_json(tally);
    return ordered_json(data);
}

std::string padding(const std::string& value, std::size_t width) {
    const auto length = lapilli::text::js_length(value);
    return std::string(width > length ? width - length : 0, ' ');
}

std::string tally_line(const std::string& name, const HitTally& tally) {
    const auto hits = number_to_js_string(tally.hits);
    const auto gets = number_to_js_string(tally.gets);
    return "  " + name + padding(name, 24) + " " + padding(hits, 6) + hits + "/" + gets +
           padding(gets, 6) + " hit  (" + lapilli::js_math::js_to_fixed(tally.hit_rate * 100, 1) +
           "%)";
}

std::string group_lines(const Tallies& group) {
    auto keys = group.keys();
    // Object.entries(...).sort() compares the stringified [key, tally] pair.
    std::ranges::sort(keys, lapilli::text::JsLess{},
                      [](const std::string& key) { return key + ",[object Object]"; });
    std::string out;
    for (const auto& key : keys) out += "\n" + tally_line(key, *group.get(key));
    return out;
}
} // namespace

// Accumulate events in encounter order, then round savings at the mean call size.
CacheStatsReport aggregate(std::span<const CacheEvent> events) {
    CacheStatsReport report;
    for (const auto& event : events) {
        if (event.at("kind") == "get") {
            const auto ns = label(event, "ns");
            const bool hit = event.contains("hit") && event.at("hit") == true;
            bump(report.global, hit);
            bump(report.by_namespace, ns, hit);
            bump(report.by_session, label(event, "session"), hit);
            if (hit && (ns == "card" || ns == "phase" || ns == "embedding"))
                ++report.estimated_calls_saved;
        } else {
            ++report.llm_calls;
            const auto& usage = event.at("usage");
            report.tokens.input_tokens += token_count(usage, "inputTokens");
            report.tokens.output_tokens += token_count(usage, "outputTokens");
            report.tokens.cache_read_tokens += token_count(usage, "cacheReadTokens");
            report.tokens.cache_creation_tokens += token_count(usage, "cacheCreationTokens");
        }
    }
    const auto mean =
        report.llm_calls == 0
            ? 0
            : (report.tokens.input_tokens + report.tokens.output_tokens) / report.llm_calls;
    report.estimated_tokens_saved = lapilli::js_math::js_round(report.estimated_calls_saved * mean);
    return report;
}

Json report_json(const CacheStatsReport& report) {
    const auto& tokens = report.tokens;
    return {{"global", tally_json(report.global)},
            {"byNamespace", group_json(report.by_namespace)},
            {"bySession", group_json(report.by_session)},
            {"llmCalls", report.llm_calls},
            {"tokens",
             {{"inputTokens", tokens.input_tokens},
              {"outputTokens", tokens.output_tokens},
              {"cacheReadTokens", tokens.cache_read_tokens},
              {"cacheCreationTokens", tokens.cache_creation_tokens}}},
            {"estimatedCallsSaved", report.estimated_calls_saved},
            {"estimatedTokensSaved", report.estimated_tokens_saved}};
}

std::string format_report(const CacheStatsReport& report) {
    auto out =
        "Anatomia cache — hit rate (structural + LLM)\n\n" + tally_line("GLOBAL", report.global);
    if (report.global.gets == 0) {
        return out +
               "\n\n  (no cache events recorded — set ANATOMIA_CACHE_LOG and run analyze/verify)";
    }
    out += "\n\nby namespace:" + group_lines(report.by_namespace);
    out += "\n\nby session:" + group_lines(report.by_session);
    out += "\n\nLLM calls made:        " + number_to_js_string(report.llm_calls);
    out += "\n  calls saved (hits):  " + number_to_js_string(report.estimated_calls_saved);
    out += "\n  tokens in/out:       " + number_to_js_string(report.tokens.input_tokens) + " / " +
           number_to_js_string(report.tokens.output_tokens) + " (prompt-cache read " +
           number_to_js_string(report.tokens.cache_read_tokens) + ", create " +
           number_to_js_string(report.tokens.cache_creation_tokens) + ")";
    out += "\n  est. tokens saved:   ~" + number_to_js_string(report.estimated_tokens_saved) +
           " (hits × mean call size)";
    return out;
}
} // namespace anatomia::cache
