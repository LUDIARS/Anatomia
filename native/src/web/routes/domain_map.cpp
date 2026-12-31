#include "map/bundle.hpp"
#include "map/search.hpp"
#include "project/map_sources.hpp"
#include "web/routes/app.hpp"

#include <lapilli/js_math.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>

namespace anatomia::web {
namespace {
using lapilli::Json;
constexpr double kMaxLimit = 50;
constexpr std::size_t kMaxQueryLength = 4096;

// The server answers an exception like Hono: 500 without its details.
template <class T>
T require(map::MapResult<T> result) {
    if (!result) throw std::runtime_error(result.error().message);
    return std::move(result).value();
}

std::vector<map::MapProjectSource> sources_of(project::ProjectManager& manager) {
    auto sources = project::map_sources(manager);
    if (!sources) throw std::runtime_error(sources.error().message);
    return std::move(sources).value();
}

Response manager_required() { return error_response("domain-map requires manager mode", 501); }

// A missing, malformed or nonpositive limit falls back to the default.
double parse_limit(const std::optional<std::string>& raw) {
    constexpr double kMaxSafeInteger = 9007199254740991;
    const auto value = raw ? lapilli::js_math::js_to_number(*raw) : 0;
    if (!std::isfinite(value) || std::trunc(value) != value || value <= 0 ||
        value > kMaxSafeInteger)
        return map::kDefaultSearchLimit;
    return std::min(value, kMaxLimit);
}

Response search(const RouteRequest& request, App& app) {
    auto* manager = app.manager();
    if (!manager) return manager_required();
    const auto query = lapilli::text::js_trim(request.query("q").value_or(""));
    if (query.empty()) return error_response("q is required", 400);
    if (lapilli::text::js_length(query) > kMaxQueryLength)
        return error_response("q is too long", 400);
    // Changed projects are refreshed by their source keys. This read route has no switch to force
    // a rebuild.
    const auto bundle = require(map::load_domain_map_bundle(sources_of(*manager)));
    const auto hits = require(map::search_domain_map(
        bundle.index, query, {.limit = parse_limit(request.query("limit")), .projects = {}}));
    constexpr std::array kFields{"project", "kind", "name",  "coreDomain", "programDomains",
                                 "paths",   "spec", "links", "score"};
    auto rows = Json::array();
    for (const auto& hit : hits) {
        const auto encoded = require(map::encode_hit(hit));
        Json row;
        for (const auto* field : kFields) row[field] = encoded.at(field);
        rows.push_back(std::move(row));
    }
    return json_response({{"query", query},
                          {"projects", bundle.index.projects},
                          {"count", hits.size()},
                          {"hits", std::move(rows)},
                          {"notes", bundle.notes}});
}

Response show(const RouteRequest& request, App& app) {
    auto* manager = app.manager();
    if (!manager) return manager_required();
    const auto& requested = request.param("project");
    const auto id = manager->resolve_id(requested);
    if (id)
        for (const auto& source : sources_of(*manager))
            if (source.id == *id)
                return json_response(require(
                    map::encode_project_map(require(map::load_project_domain_map(source)))));
    return error_response("no such project \"" + requested + "\"", 404);
}

constexpr std::array kRoutes{
    RouteHandler{"GET", "/api/domain-map/search", search},
    RouteHandler{"GET", "/api/domain-map/:project", show},
};
} // namespace

std::span<const RouteHandler> domain_map_routes() { return kRoutes; }
} // namespace anatomia::web
