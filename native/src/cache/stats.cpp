#include "stats.hpp"

#include "cost_estimate.hpp"
#include "json_order.hpp"

#include <lapilli/js_math.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <limits>
#include <utility>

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

template <class Decode>
std::string group_lines(const Tallies& group, Decode decode) {
    auto keys = group.keys();
    // Object.entries(...).sort() compares the stringified [key, tally] pair.
    std::ranges::sort(keys, {}, [&](const auto& key) {
        auto name = decode(key);
        name.append(u",[object Object]");
        return name;
    });
    std::string out;
    // Only the terminal display encodes a lone unit as U+FFFD, just as Node stdout does.
    for (const auto& key : keys)
        out += "\n" + tally_line(lapilli::text::to_utf8(decode(key)), *group.get(key));
    return out;
}

template <class Labels>
void accumulate(CacheStatsReport& report, const Json& event, Labels labels) {
    if (event.at("kind") == "get") {
        const auto [ns, session] = labels();
        const bool hit = event.contains("hit") && event.at("hit") == true;
        bump(report.global, hit);
        bump(report.by_namespace, ns, hit);
        bump(report.by_session, session, hit);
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

void finalize(CacheStatsReport& report) {
    const auto mean =
        report.llm_calls == 0
            ? 0
            : (report.tokens.input_tokens + report.tokens.output_tokens) / report.llm_calls;
    report.estimated_tokens_saved = lapilli::js_math::js_round(report.estimated_calls_saved * mean);
}
} // namespace

CacheStatsReport aggregate(std::span<const CacheEvent> events) {
    CacheStatsReport report;
    for (const auto& event : events) {
        accumulate(report, event,
                   [&] { return std::pair{label(event, "ns"), label(event, "session")}; });
    }
    finalize(report);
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

namespace {
template <class Decode>
std::string format_text(const CacheStatsReport& report, Decode decode) {
    auto out =
        "Anatomia cache — hit rate (structural + LLM)\n\n" + tally_line("GLOBAL", report.global);
    if (report.global.gets == 0) {
        return out +
               "\n\n  (no cache events recorded — set ANATOMIA_CACHE_LOG and run analyze/verify)";
    }
    out += "\n\nby namespace:" + group_lines(report.by_namespace, decode);
    out += "\n\nby session:" + group_lines(report.by_session, decode);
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
} // namespace

std::string format_report(const CacheStatsReport& report) {
    return format_text(report, lapilli::text::to_utf16);
}

Expected<std::string, CacheError> CacheStatsReport::format_transcript(
    std::span<const CacheValue> events, const CostParams& params, bool json) noexcept {
    try {
        // The tagged grouping keys remain local. No metadata field needs a UTF-8 projection.
        CacheStatsReport report;
        for (const auto& row : events) {
            accumulate(report, row.value_,
                       [&] { return std::pair{row.group_key("ns"), row.group_key("session")}; });
        }
        finalize(report);
        const auto cost = estimate_cost(report, {}, params);
        if (json) {
            auto data = report_json(report);
            data["cost"] = cost_json(cost);
            return CacheValue(std::move(data), true).stringify(2);
        }
        auto text = format_text(report, CacheValue::group_text);
        if (cost) text += "\n\n" + format_cost(*cost, params);
        return text;
    } catch (const Json::exception&) {
        return Unexpected{CacheError::Invalid};
    } catch (...) {
        return Unexpected{CacheError::Internal};
    }
}
} // namespace anatomia::cache
