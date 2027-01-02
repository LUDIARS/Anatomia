// Screen detection plus explicit canonical scene sync and read routes.
#include "knowledge/json.hpp"
#include "scenes/json.hpp"
#include "scenes/store.hpp"
#include "screens/detect.hpp"
#include "screens/json.hpp"
#include "web/routes/knowledge.hpp"
#include "web/routes/knowledge_pages.hpp"

#include <algorithm>
#include <array>
#include <stdexcept>

namespace anatomia::web {
namespace {
using detail::KnowledgeResult;
using lapilli::Json;

Response page(const RouteRequest& request, App&) {
    return html_response(scene_knowledge_page(request.param("id")));
}

// Every failure reads as an unknown project.
Response read_screens(const RouteRequest& request, App& app) {
    const auto& id = request.param("id");
    const auto context = app.source().resolve(id);
    if (context)
        if (const auto graph = screens::detect_screens(**context))
            return json_response(screens::graph_json(*graph));
    return error_response("no such project \"" + id + "\"", 404);
}

// Without a registry the legacy layers are derived on every request, and a failure is a plain 500.
Response derived_scenes(const App& app, const project::Project& project) {
    const auto context = app.source().resolve(project.id);
    if (!context) throw std::runtime_error(context.error().message);
    const auto screens = screens::detect_screens(**context);
    if (!screens) throw std::runtime_error(std::string{screens::to_string(screens.error())});
    const auto derived = scenes::derive_scenes(**context, *screens);
    if (!derived) throw std::runtime_error(derived.error().message);
    const auto layers = scenes::scene_layers_json(
        *derived, scenes::load_scene_records(project.root_path, project.name));
    if (!layers) throw std::runtime_error(layers.error().message);
    return json_response(*layers);
}

// An unsynced project is an empty stale projection, so the page can offer the first sync.
Response unsynced_scenes(const knowledge::KnowledgeApplicationService& service) {
    const auto status = service.status();
    if (!status) throw std::runtime_error(status.error().message);
    return json_response(
        {{"manifest", nullptr},
         {"knowledgeHead", status->knowledge_head ? Json(*status->knowledge_head) : Json(nullptr)},
         {"scenes", Json::array()},
         {"observations", Json::array()},
         {"stale", true},
         {"staleReasons", status->stale_reasons},
         {"derived", nullptr},
         {"manual", Json::array()},
         {"merged", Json::array()}});
}

Response read_scenes(const RouteRequest& request, App& app) {
    const auto& id = request.param("id");
    const auto projects = app.source().projects();
    const auto listed = std::ranges::find(projects, id, &project::Project::id);
    if (listed == projects.end()) return error_response("no such project \"" + id + "\"", 404);
    if (!app.manager()) return derived_scenes(app, *listed);
    auto service = detail::knowledge_service(*app.manager(), id);
    if (!service) return error_response(service.error().message, 409);
    const auto inspection = service->scenes().query();
    if (!inspection) {
        if (inspection.error().code == knowledge::KnowledgeError::Missing)
            return unsynced_scenes(*service);
        return error_response(inspection.error().message, 409);
    }
    auto body = knowledge::encode(*inspection);
    body.update(scenes::compatibility_json(*inspection));
    return json_response(body);
}

KnowledgeResult<Json> sync(const RouteRequest& request, App& app) {
    const auto body = detail::json_body(request);
    if (!body) return Unexpected{body.error()};
    const auto has_head = detail::has_field(*body, "expectedHead");
    if (!has_head) return Unexpected{has_head.error()};
    if (!*has_head) return Unexpected{detail::bad_request("scene sync requires expectedHead")};
    auto service = detail::knowledge_service(*app.manager(), request.param("id"));
    if (!service) return Unexpected{service.error()};
    knowledge::SceneSyncApproval approval;
    approval.confirm_sync = body->contains("confirmSync") && body->at("confirmSync") == true;
    const auto& head = body->at("expectedHead");
    if (!head.is_null())
        approval.expected_head =
            head.is_string() ? head.get<std::string>() : lapilli::json::stringify(head);
    const auto result = service->scenes().sync(approval);
    if (!result) return Unexpected{result.error()};
    return knowledge::encode(*result);
}

Response sync_scenes(const RouteRequest& request, App& app) {
    if (!app.manager()) return error_response(detail::kManagerRequired, 501);
    const auto result = sync(request, app);
    if (result) return json_response(*result);
    const auto& [code, message, conflict] = result.error();
    if (detail::names_unknown_project(message)) return error_response(message, 404);
    const bool changed = conflict || detail::mentions(message, "conflict") ||
                         detail::mentions(message, "changed") ||
                         detail::mentions(message, "expectedhead");
    return error_response(message, changed ? 409 : 400);
}
} // namespace

std::span<const RouteHandler> screens_routes() {
    static constexpr std::array kRoutes{
        RouteHandler{"GET", "/scene-knowledge/:id", page, true},
        RouteHandler{"GET", "/api/projects/:id/screens", read_screens},
        RouteHandler{"GET", "/api/projects/:id/scenes", read_scenes},
        RouteHandler{"POST", "/api/projects/:id/scenes/sync", sync_scenes},
    };
    return kRoutes;
}
} // namespace anatomia::web
