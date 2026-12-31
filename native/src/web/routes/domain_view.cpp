#include "web/routes/app.hpp"
#include "web_cache/build.hpp"

#include <array>

namespace anatomia::web {
namespace {
// The artifact is keyed by the source fingerprint, so a restarted server answers from disk. Every
// failure, whatever its cause, reads as an unknown project.
Response domain_view(const RouteRequest& request, App& app) {
    const auto& id = request.param("id");
    const auto payload = app.source().cached_artifact(
        id, "domain-view", [](const auto& ctx) -> project::ProjectResult<lapilli::Json> {
            auto view = web_cache::build_domain_view(ctx);
            if (!view) return Unexpected{project::ProjectError{std::move(view.error().message)}};
            return std::move(*view);
        });
    if (!payload) return error_response("no such project \"" + id + "\"", 404);
    return json_response(*payload);
}

constexpr std::array kRoutes{
    RouteHandler{"GET", "/api/projects/:id/domain-view", domain_view},
};
} // namespace

std::span<const RouteHandler> domain_view_routes() { return kRoutes; }
} // namespace anatomia::web
