// The access patterns of one project.
#include "patterns/detect.hpp"

#include "patterns/json.hpp"
#include "web/routes/app.hpp"

#include <array>
#include <stdexcept>

namespace anatomia::web {
namespace {
Response access_patterns(const RouteRequest& request, App& app) {
    const auto& id = request.param("id");
    const auto context = app.source().resolve(id);
    if (!context) return error_response("no such project \"" + id + "\"", 404);
    const auto found = patterns::detect_access_patterns(**context);
    if (!found) throw std::runtime_error(std::string{patterns::to_string(found.error())});
    return json_response(patterns::patterns_json(*found));
}
} // namespace

std::span<const RouteHandler> patterns_routes() {
    static constexpr std::array kRoutes{
        RouteHandler{"GET", "/api/projects/:id/access-patterns", access_patterns},
    };
    return kRoutes;
}
} // namespace anatomia::web
