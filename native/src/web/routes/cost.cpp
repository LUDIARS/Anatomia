// Cost summaries which other services push, and their totals for the panel.
#include "cost/aggregate.hpp"
#include "cost/feed.hpp"
#include "web/routes/knowledge.hpp"

#include <lapilli/text.hpp>

#include <array>
#include <chrono>
#include <cmath>
#include <stdexcept>

namespace anatomia::web {
namespace {
using lapilli::Json;

// The number, or 0 for anything else. JSON has no infinity, but 1e999 parses to one.
double number(const Json* value) {
    if (!value || !value->is_number()) return 0;
    const auto result = lapilli::json::js_number_value(*value);
    return std::isfinite(result) ? result : 0;
}

const Json* field(const Json& row, std::string_view key) {
    return row.is_object() && row.contains(key) ? &row.at(key) : nullptr;
}

std::optional<std::string> trimmed(const Json* value) {
    if (!value || !value->is_string()) return std::nullopt;
    auto text = std::string{lapilli::text::js_trim(value->get_ref<const std::string&>())};
    if (text.empty()) return std::nullopt;
    return text;
}

double now_ms() {
    const auto now = std::chrono::system_clock::now().time_since_epoch();
    return static_cast<double>(std::chrono::duration_cast<std::chrono::milliseconds>(now).count());
}

std::optional<cost::CostFeedEntry> entry(const Json& row, const std::string& service, double ts) {
    const auto session = trimmed(field(row, "sessionId"));
    if (!session) return std::nullopt;
    cost::CostFeedEntry out = {{"ts", ts}, {"service", service}, {"sessionId", *session}};
    for (const std::string_view key : {"model", "backend"})
        if (const auto* value = field(row, key); value && value->is_string())
            out[std::string{key}] = *value;
    for (const std::string_view key : {"calls", "inputTokens", "outputTokens", "cacheReadTokens",
                                       "cacheCreationTokens", "costUsd"})
        out[std::string{key}] = number(field(row, key));
    return out;
}

Response failed(std::string_view message) {
    return json_response({{"ok", false}, {"error", message}}, 400);
}

Response record(const RouteRequest& request, App&) {
    const auto body = detail::json_body(request);
    if (!body) return failed("invalid json");
    if (body->is_null()) throw std::runtime_error("cannot read properties of null");
    const auto service = trimmed(field(*body, "service"));
    if (!service) return failed("service required");
    const auto given = number(field(*body, "ts"));
    const auto ts = given != 0 ? given : now_ms();
    const auto feed = cost::get_cost_feed();
    std::size_t recorded = 0;
    if (const auto* rows = field(*body, "sessions"); rows && rows->is_array()) {
        for (const auto& row : *rows) {
            auto item = entry(row, *service, ts);
            if (!item) continue;
            feed->record(std::move(*item));
            ++recorded;
        }
    }
    feed->flush();
    return json_response({{"ok", true}, {"recorded", recorded}});
}

Response report(const RouteRequest&, App&) {
    return json_response(cost::aggregate_cost_feed(cost::get_cost_feed()->read()));
}
} // namespace

std::span<const RouteHandler> cost_routes() {
    static constexpr std::array kRoutes{
        RouteHandler{"POST", "/api/cost-feed", record, true},
        RouteHandler{"GET", "/api/cost-feed", report, true},
    };
    return kRoutes;
}
} // namespace anatomia::web
