// The graph, its metrics and domains, and the three lenses over a recorded trace.
#include "web/routes/data.hpp"

#include "common/js/text.hpp"
#include "common/json_records.hpp"
#include "core/analyze.hpp"
#include "domains/core/card.hpp"
#include "dynamic/json.hpp"
#include "dynamic/record/ingest.hpp"
#include "supply/metrics.hpp"
#include "web/routes/app.hpp"

#include <array>
#include <set>
#include <stdexcept>
#include <tuple>

namespace anatomia::web {
namespace {
using lapilli::Json;

// An unknown project is an uncaught exception in Node, which Hono answers with a plain 500.
ContextSource::Context context_of(const RouteRequest& request, const App& app) {
    const auto context = app.source().resolve(request.query("project"));
    if (!context) throw std::runtime_error(context.error().message);
    return *context;
}

Response graph(const RouteRequest& request, App& app) {
    const auto context = context_of(request, app);
    const auto nodes = context->graph.all_nodes();
    auto edges = Json::array();
    std::set<std::tuple<std::string, std::string, EdgeKind>> seen;
    for (const auto& node : nodes) {
        for (const auto& edge : context->graph.edges_from(node.id))
            if (seen.emplace(edge.from.value, edge.to.value, edge.kind).second)
                edges.push_back(records::encode(edge));
    }
    return json_response({{"nodes", records::encode(nodes)}, {"edges", std::move(edges)}});
}

Response metrics(const RouteRequest& request, App& app) {
    const auto context = context_of(request, app);
    const auto measured = supply::compute_metrics(context->graph);
    if (!measured) throw std::runtime_error("cannot measure the graph");
    auto rows = Json::array();
    for (const auto& row : *measured)
        rows.push_back({{"anchor", row.anchor.value},
                        {"domainOverlap", row.domain_overlap},
                        {"sharedStateFanIn", row.shared_state_fan_in},
                        {"crossDomainDepth", row.cross_domain_depth},
                        {"cyclomatic", row.cyclomatic},
                        {"fanIn", row.fan_in},
                        {"fanOut", row.fan_out},
                        {"coupling", row.coupling}});
    return json_response(rows);
}

Response domains(const RouteRequest& request, App& app) {
    const auto context = context_of(request, app);
    auto names = Json::array();
    if (context->domains) {
        for (const auto& domain : *context->domains)
            if (!domain.implementors.empty()) names.push_back(domain.domain);
    }
    return json_response({{"domains", std::move(names)}, {"cards", Json::array()}});
}

Response timeline(const RouteRequest& request, App& app) {
    constexpr double kDefaultWindow = 60;
    const auto given = request.query("window").value_or("");
    const auto window = given.empty() ? kDefaultWindow : js::parse_int(given);
    const auto frames = app.state<TraceState>().source.recent_frames(window);
    return json_response(dynamic::timeline_json(dynamic::build_timeline(frames, window)));
}

Response active(const RouteRequest& request, App& app) {
    const auto context = context_of(request, app);
    const auto zones = app.state<TraceState>().source.current_active_zone_set();
    return json_response(
        dynamic::overlay_json(dynamic::build_active_overlay(zones, context->graph.all_nodes())));
}

Response where(const RouteRequest& request, App& app) {
    const auto& source = app.state<TraceState>().source;
    const auto frame = source.current_frame();
    if (!frame)
        return json_response({{"frameId", 0},
                              {"domain", nullptr},
                              {"functionAnchorId", nullptr},
                              {"label", "no trace data"},
                              {"phase", nullptr}});
    const auto context = context_of(request, app);
    const auto cards = dynamic::cards_from_domains(
        context->domains ? std::span<const domains::DetectionResult>{*context->domains}
                         : std::span<const domains::DetectionResult>{});
    return json_response(dynamic::where_json(
        dynamic::build_where(frame->frame_id, source.current_active_zone_set(), cards)));
}
} // namespace

std::span<const RouteHandler> data_routes() {
    static constexpr std::array kRoutes{
        RouteHandler{"GET", "/api/graph", graph},
        RouteHandler{"GET", "/api/metrics", metrics},
        RouteHandler{"GET", "/api/domains", domains},
        RouteHandler{"GET", "/api/trace/timeline", timeline},
        RouteHandler{"GET", "/api/trace/active", active},
        RouteHandler{"GET", "/api/trace/where", where},
    };
    return kRoutes;
}
} // namespace anatomia::web
