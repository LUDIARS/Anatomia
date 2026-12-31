// @spec 仕様リンク
#include "common/json_records.hpp"
#include "project/cache.hpp"
#include "spec/ratify.hpp"
#include "spec/stability.hpp"
#include "web/routes/app.hpp"

#include <array>
#include <vector>

namespace anatomia::web {
namespace {
Response unknown_project(std::string_view id) {
    return error_response("no such project \"" + std::string{id} + "\"", 404);
}

Response candidates(const RouteRequest& request, App& app) {
    if (!app.manager()) return error_response("spec-link candidates require manager mode", 501);
    const auto& id = request.param("id");
    const auto project = app.source().registered(id);
    if (!project) return unknown_project(id);
    // A new analysis folds its links into the stability state before it is read here.
    const auto ctx = app.manager()->get_context(project->id);
    if (!ctx) return error_response(ctx.error().message, 500);
    const auto state = spec::load_stability(project->root_path);
    if (!state) return error_response(state.error().message, 500);
    const auto threshold = spec::promote_streak_threshold();
    if (!threshold) return error_response(threshold.error().message, 500);
    const auto links = (*ctx)->links.value_or(std::vector<Link>{});
    const auto stable = spec::promotion_candidates(*state, links, *threshold);
    if (!stable) return error_response(stable.error().message, 500);
    auto rows = Json::array();
    for (const auto& entry : *stable)
        rows.push_back({{"link", records::encode(entry.link)}, {"streak", entry.streak}});
    return json_response(
        {{"project", project->id}, {"threshold", *threshold}, {"candidates", std::move(rows)}});
}

std::string text_field(const Json& body, std::string_view key) {
    if (!body.is_object()) return {};
    const auto found = body.find(key);
    return found != body.end() && found->is_string() ? found->get<std::string>() : std::string{};
}

Response ratify(const RouteRequest& request, App& app) {
    if (!app.manager()) return error_response("spec-link ratify requires manager mode", 501);
    const auto& id = request.param("id");
    const auto project = app.source().registered(id);
    if (!project) return unknown_project(id);
    const auto body = request.json();
    if (!body) return error_response("body must be JSON", 400);
    // Reading a field of null throws past the handler in Node.
    if (body->is_null())
        return Response::text(500, "Internal Server Error", "text/plain; charset=UTF-8");
    const auto from = text_field(*body, "from");
    const auto to = text_field(*body, "to");
    if (from.empty() || to.empty())
        return error_response("from (anchor) and to (clause id) are required", 400);

    const auto ctx = app.manager()->get_context(project->id);
    if (!ctx) return error_response(ctx.error().message, 500);
    const auto links = (*ctx)->links.value_or(std::vector<Link>{});
    const auto clauses = (*ctx)->spec_clauses.value_or(std::vector<SpecClause>{});
    const auto result = spec::ratify_link({.repo_root = project->root_path,
                                           .from = from,
                                           .to = to,
                                           .links = links,
                                           .spec_clauses = clauses});
    if (!result) {
        const auto& error = result.error();
        const auto rejected = error.code == spec::SpecError::UnknownClause ||
                              error.code == spec::SpecError::MissingEndpoints;
        return error_response(error.message, rejected ? 400 : 500);
    }
    // The next analysis merges the ratified set that was just written.
    app.manager()->cache().invalidate(project->id);
    return json_response({{"project", project->id},
                          {"link", records::encode(result->link)},
                          {"path", result->path},
                          {"wasProposed", result->was_proposed}});
}
} // namespace

std::span<const RouteHandler> spec_links_routes() {
    static constexpr std::array kRoutes{
        RouteHandler{"GET", "/api/projects/:id/spec-links/candidates", candidates},
        RouteHandler{"POST", "/api/projects/:id/spec-links/ratify", ratify}};
    return kRoutes;
}
} // namespace anatomia::web
