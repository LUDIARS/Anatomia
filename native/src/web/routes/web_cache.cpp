#include "project/cache.hpp"
#include "web/routes/app.hpp"
#include "web_cache/domain_locator_store.hpp"

#include <lapilli/js_math.hpp>

#include <array>
#include <utility>

namespace anatomia::web {
namespace {
using lapilli::Json;

// The cache directory of a registered project, or the response that refuses the request.
Expected<std::string, Response> locator_dir(const RouteRequest& request, App& app) {
    if (app.manager() == nullptr) return Unexpected{error_response("manager-required", 501)};
    const auto& id = request.param("id");
    if (!app.manager()->get(id)) return Unexpected{error_response("project-not-found", 404)};
    auto dir = app.manager()->cache().dir_for(id);
    if (!dir) return Unexpected{error_response("Error: " + dir.error().message, 500)};
    return std::move(*dir);
}

Response locator_response(const web_cache::LocatorResult<Json>& result) {
    if (result) return json_response(*result);
    const auto& [code, message] = result.error();
    return json_response({{"error", web_cache::to_string(code)}, {"message", message}},
                         code == web_cache::LocatorErrorCode::DomainNotFound ? 404 : 409);
}

Response map_domains(const RouteRequest& request, App& app) {
    const auto dir = locator_dir(request, app);
    if (!dir) return dir.error();
    return locator_response(web_cache::list_prepared_domains(*dir));
}

Response map_functions(const RouteRequest& request, App& app) {
    const auto dir = locator_dir(request, app);
    if (!dir) return dir.error();
    auto layer = request.query("layer");
    if (layer && !layer->empty() && *layer != "business" && *layer != "program")
        return error_response("invalid-layer", 400);
    const auto number = [&](std::string_view name, double fallback) {
        const auto text = request.query(name);
        return text ? lapilli::js_math::js_to_number(*text) : fallback;
    };
    const double limit = number("limit", 50);
    const double offset = number("offset", 0);
    if (!lapilli::js_math::js_is_safe_integer(limit) || limit < 1 ||
        !lapilli::js_math::js_is_safe_integer(offset) || offset < 0)
        return error_response("invalid-page", 400);
    return locator_response(
        web_cache::list_prepared_functions(*dir, {.domain_id = request.param("domainId"),
                                                  .limit = limit,
                                                  .offset = offset,
                                                  .layer = std::move(layer),
                                                  .name = request.query("name")}));
}

Response map_function(const RouteRequest& request, App& app) {
    const auto dir = locator_dir(request, app);
    if (!dir) return dir.error();
    return locator_response(web_cache::find_prepared_function(*dir, request.param("anchor")));
}

constexpr std::array kRoutes{
    RouteHandler{"GET", "/api/projects/:id/map/domains", map_domains},
    RouteHandler{"GET", "/api/projects/:id/map/functions/:domainId", map_functions},
    RouteHandler{"GET", "/api/projects/:id/map/function/:anchor", map_function},
};
} // namespace

std::span<const RouteHandler> web_cache_routes() { return kRoutes; }

} // namespace anatomia::web
