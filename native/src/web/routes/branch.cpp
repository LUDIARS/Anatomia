// @spec feature: ブランチ差分解析（branch diff）
#include "branch/diff.hpp"
#include "branch/git.hpp"
#include "branch/json.hpp"
#include "web/routes/app.hpp"

#include <array>

namespace anatomia::web {
namespace {
Response unknown_project(std::string_view id) {
    return error_response("no such project \"" + std::string{id} + "\"", 404);
}

// An exception that escapes a Hono handler.
Response internal_error() {
    return Response::text(500, "Internal Server Error", "text/plain; charset=UTF-8");
}

Response branch_diff(const RouteRequest& request, App& app) {
    const auto& id = request.param("id");
    const auto ctx = app.source().resolve(id);
    if (!ctx) return unknown_project(id);
    const auto diff = branch::compute_branch_diff(**ctx, {.base = request.query("base")});
    return diff ? json_response(branch::to_json(*diff)) : internal_error();
}

Response branches(const RouteRequest& request, App& app) {
    const auto& id = request.param("id");
    const auto ctx = app.source().resolve(id);
    if (!ctx) return unknown_project(id);
    const auto& root = (*ctx)->repo_path;
    const auto current = branch::current_branch(root);
    const auto candidates = branch::list_branches(root);
    const auto base = branch::resolve_base(root);
    if (!current || !candidates || !base) return internal_error();
    return json_response({{"current", *current ? Json(**current) : Json(nullptr)},
                          {"autoBase", *base ? Json((*base)->ref) : Json(nullptr)},
                          {"candidates", *candidates}});
}
} // namespace

std::span<const RouteHandler> branch_routes() {
    static constexpr std::array kRoutes{
        RouteHandler{"GET", "/api/projects/:id/branch-diff", branch_diff},
        RouteHandler{"GET", "/api/projects/:id/branches", branches}};
    return kRoutes;
}
} // namespace anatomia::web
