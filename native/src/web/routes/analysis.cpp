// @spec ルートのマウント順
#include "domains/core/spec_links.hpp"
#include "domains/retune/load_taxonomy.hpp"
#include "review/build.hpp"
#include "review/json.hpp"
#include "supply/hotspots.hpp"
#include "web/export/document.hpp"
#include "web/export/vis_data.hpp"
#include "web/routes/app.hpp"

#include <lapilli/js_math.hpp>

#include <array>
#include <cmath>
#include <utility>

namespace anatomia::web {
namespace {
using Built = project::ProjectResult<Json>;

// Every failure of these routes, whatever its cause, reads as an unknown project.
Response unknown_project(std::string_view id) {
    return error_response("no such project \"" + std::string{id} + "\"", 404);
}

Unexpected<project::ProjectError> failed(std::string message) {
    return Unexpected{project::ProjectError{std::move(message)}};
}

// The artifact is keyed by the source fingerprint, so a restarted server answers from disk.
Response artifact(const RouteRequest& request, App& app, std::string_view name,
                  const project::ProjectManager::ArtifactBuilder& build) {
    const auto& id = request.param("id");
    const auto value = app.source().cached_artifact(id, name, build);
    return value ? json_response(*value) : unknown_project(id);
}

// A snapshot from before the health check has no warnings.
Json summary_body(std::string_view id, const project::SummaryCounts& counts) {
    Json body{{"id", id},
              {"files", counts.files},
              {"functions", counts.functions},
              {"nodes", counts.nodes},
              {"edges", counts.edges},
              {"domains", counts.domains},
              {"links", counts.links}};
    if (counts.warnings) body["warnings"] = *counts.warnings;
    if (counts.domain_health) body["domainHealth"] = *counts.domain_health;
    return body;
}

Response summary(const RouteRequest& request, App& app) {
    const auto& id = request.param("id");
    // A stale snapshot answers at once and refreshes in the background.
    const auto counts = app.source().summary(id, true);
    return counts ? json_response(summary_body(id, *counts)) : unknown_project(id);
}

Response hotspots(const RouteRequest& request, App& app) {
    return artifact(request, app, "hotspots", [](const auto& ctx) -> Built {
        const auto rows = supply::build_hotspots(ctx);
        if (!rows) return failed(rows.error().message);
        auto items = Json::array();
        for (const auto& row : *rows)
            items.push_back({{"anchor", row.anchor.value},
                             {"name", row.name},
                             {"file", row.file},
                             {"line", row.line},
                             {"coupling", row.coupling},
                             {"cyclomatic", row.cyclomatic},
                             {"fanIn", row.fan_in},
                             {"fanOut", row.fan_out},
                             {"domainOverlap", row.domain_overlap},
                             {"crossDomainDepth", row.cross_domain_depth}});
        return items;
    });
}

Response spec_links(const RouteRequest& request, App& app) {
    return artifact(request, app, "spec-links", [](const auto& ctx) -> Built {
        const auto rows = domains::build_spec_links(ctx);
        if (!rows) return failed(rows.error().message);
        auto items = Json::array();
        for (const auto& row : *rows) items.push_back(domains::to_json(row));
        return items;
    });
}

Response detected_domains(const RouteRequest& request, App& app) {
    return artifact(request, app, "domains", [](const auto& ctx) -> Built {
        auto items = Json::array();
        if (!ctx.domains) return items;
        for (const auto& domain : *ctx.domains)
            items.push_back({{"domain", domain.domain},
                             {"implementorCount", domain.implementors.size()},
                             {"conforms", domain.conforms},
                             {"violationCount", domain.violations.size()}});
        return items;
    });
}

Response vis_data(const RouteRequest& request, App& app) {
    return artifact(request, app, "vis-data-v2", [](const auto& ctx) -> Built {
        VisBuildOptions options;
        if (auto resolver = domains::retune::load_taxonomy_resolver(ctx.repo_path))
            options.module_resolver = std::move(*resolver);
        const auto data = build_vis_data(ctx, std::nullopt, options);
        if (!data) return failed(std::string{to_string(data.error())});
        return detail::graph_payload(*data);
    });
}

// Number(query), if it is a usable limit.
std::optional<double> limit(const RouteRequest& request, std::string_view name) {
    const auto text = request.query(name);
    if (!text) return std::nullopt;
    const auto value = lapilli::js_math::js_to_number(*text);
    if (!std::isfinite(value) || value <= 0) return std::nullopt;
    return value;
}

Response structural_review(const RouteRequest& request, App& app) {
    const review::ReviewOptions options{.top_hotspots = limit(request, "topHotspots"),
                                        .max_list = limit(request, "maxList")};
    // Each pair of limits has its own cached report.
    std::string name = "review-quality-v1";
    if (options.top_hotspots || options.max_list) {
        const auto part = [](const std::optional<double>& value) {
            return value ? lapilli::json::number_to_js_string(*value) : "d";
        };
        name += "-t" + part(options.top_hotspots) + "-m" + part(options.max_list);
    }
    return artifact(request, app, name, [&](const auto& ctx) -> Built {
        const auto report = review::build_review(ctx, options);
        if (!report) return failed(report.error().message);
        return review::to_json(*report);
    });
}
} // namespace

std::span<const RouteHandler> analysis_routes() {
    static constexpr std::array kRoutes{
        RouteHandler{"GET", "/api/projects/:id/summary", summary},
        RouteHandler{"GET", "/api/projects/:id/hotspots", hotspots},
        RouteHandler{"GET", "/api/projects/:id/spec-links", spec_links},
        RouteHandler{"GET", "/api/projects/:id/domains", detected_domains},
        RouteHandler{"GET", "/api/projects/:id/vis-data", vis_data},
        RouteHandler{"GET", "/api/projects/:id/review", structural_review}};
    return kRoutes;
}
} // namespace anatomia::web
