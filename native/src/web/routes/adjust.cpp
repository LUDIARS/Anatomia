// Read-only view of the legacy adjustment model. Every authoritative write goes through the gates.
// @implements SPEC-knowledge-adapter-migration
#include "domains/retune/taxonomy_store.hpp"
#include "knowledge/application/manager_port.hpp"
#include "knowledge/json.hpp"
#include "web/routes/knowledge.hpp"

#include <array>
#include <stdexcept>

namespace anatomia::web {
namespace {
using lapilli::Json;

Response removed(const RouteRequest&, App&) {
    return error_response(
        "legacy direct write was removed; use /domain-organization Gate A/B/C "
        "or /scenes/sync",
        410);
}

// A reserved domain name in the taxonomy is not caught by the Node route.
Json taxonomy_json(const project::Project& project) {
    auto document = domains::retune::load_taxonomy_document(project.root_path, project.name);
    if (!document) throw std::runtime_error(document.error().message);
    if (*document) return std::move(**document);
    return {
        {"version", 1}, {"project", project.name}, {"iterations", 0}, {"domains", Json::array()}};
}

Response model(const RouteRequest& request, App& app) {
    if (!app.manager()) return error_response("adjustment requires manager mode", 501);
    auto port = knowledge::knowledge_port_from_manager(*app.manager(), request.param("id"));
    if (!port) return error_response(port.error().message, 404);
    Json body{{"taxonomy", taxonomy_json(*port->project)}};
    auto service = knowledge::KnowledgeApplicationService::create(std::move(*port));
    if (!service) throw std::runtime_error(service.error().message);
    const auto inspection = service->scenes().query();
    if (inspection) {
        body["scenes"] = knowledge::encode(*inspection).at("scenes");
        body["sceneStatus"] = {{"knowledgeHead", inspection->manifest.knowledge_head},
                               {"sourceRevision", inspection->manifest.source_revision},
                               {"stale", inspection->stale},
                               {"staleReasons", inspection->stale_reasons}};
    } else {
        body["scenes"] = Json::array();
        body["sceneStatus"] = {{"stale", true},
                               {"staleReasons", Json::array({inspection.error().message})}};
    }
    body["authoritativeWrites"] = "knowledge-gates";
    return json_response(body);
}
} // namespace

std::span<const RouteHandler> adjust_routes() {
    static constexpr std::array kRoutes{
        RouteHandler{"GET", "/api/projects/:id/adjust/model", model},
        RouteHandler{"POST", "/api/projects/:id/adjust/domain", removed},
        RouteHandler{"POST", "/api/projects/:id/adjust/module", removed},
        RouteHandler{"POST", "/api/projects/:id/adjust/scene", removed},
        RouteHandler{"POST", "/api/projects/:id/adjust/domain-organization", removed},
        RouteHandler{"POST", "/api/projects/:id/adjust/retune", removed},
    };
    return kRoutes;
}
} // namespace anatomia::web
