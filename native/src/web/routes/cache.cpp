// Counters of the analysis results and of the LLM cache. Both are per process, not per project.
#include "project/cache.hpp"

#include "cache/cost_estimate.hpp"
#include "cache/stats.hpp"
#include "cache/transcript.hpp"
#include "web/routes/app.hpp"

#include <lapilli/process.hpp>

#include <array>

namespace anatomia::web {
namespace {
using lapilli::Json;

Response analysis_cache(const RouteRequest&, App& app) {
    auto* manager = app.manager();
    if (!manager) return json_response({{"backend", "unavailable"}});
    const auto& status = manager->cache().status();
    return json_response({{"backend", status.redis ? "redis+disk" : "disk"},
                          {"redis",
                           {{"hits", status.redis_hits},
                            {"misses", status.redis_misses},
                            {"writes", status.redis_writes},
                            {"errors", status.redis_errors}}},
                          {"artifactHits", status.artifact_hits},
                          {"artifactMisses", status.artifact_misses}});
}

Response cache_stats(const RouteRequest& request, App&) {
    const auto env = lapilli::process::current_environment();
    const auto path = lapilli::process::env_get(env, "ANATOMIA_CACHE_LOG").value_or("");
    if (path.empty()) return json_response({{"enabled", false}});
    const auto report = cache::aggregate(cache::read_events(path));
    const auto stats = cache::report_json(report);
    Json body = {{"enabled", true},
                 {"logPath", path},
                 {"report", stats},
                 {"cost", cache::cost_json(cache::estimate_cost(report))}};
    if (const auto id = request.query("session"); id && !id->empty()) {
        const auto& sessions = stats.at("bySession");
        body["session"] = {{"id", *id},
                           {"tally", sessions.contains(*id) ? sessions.at(*id) : Json(nullptr)},
                           {"cost", cache::cost_json(cache::estimate_cost(report, *id))}};
    }
    return json_response(body);
}
} // namespace

std::span<const RouteHandler> cache_routes() {
    static constexpr std::array kRoutes{
        RouteHandler{"GET", "/api/analysis-cache", analysis_cache},
        RouteHandler{"GET", "/api/cache-stats", cache_stats, true},
    };
    return kRoutes;
}
} // namespace anatomia::web
