// @spec プロジェクト管理 API
#include "project/analysis_queue.hpp"
#include "project/cache.hpp"
#include "project/query.hpp"
#include "web/routes/card_model.hpp"
#include "web/routes/knowledge.hpp"

#include <lapilli/text.hpp>

#include <algorithm>
#include <array>
#include <memory>
#include <stdexcept>

namespace anatomia::web {
namespace {
using lapilli::Json;
using project::AnalysisQueue;
using project::ProjectManager;

// One queue per server. Its thread is joined before the app gives up the manager and the gate.
struct AnalysisJobs {
    // The queue's thread hands contexts over, so the queue is destroyed first.
    detail::CardWarmer warmer;
    std::unique_ptr<AnalysisQueue> queue;
};

AnalysisQueue& analysis_queue(App& app) {
    auto& jobs = app.state<AnalysisJobs>();
    if (!jobs.queue)
        jobs.queue = std::make_unique<AnalysisQueue>(
            [&app, &warmer = jobs.warmer](const std::string& id,
                                          const AnalysisQueue::SetPhase& set_phase)
                -> Expected<project::AnalysisJobResult, std::string> {
                const std::scoped_lock lock(app.gate());
                auto& manager = *app.manager();
                set_phase("invalidating cache");
                manager.cache().invalidate(id);
                set_phase("analyzing");
                const auto context = manager.analyze_project(id);
                if (!context) return Unexpected{context.error().message};
                set_phase("prewarming");
                warmer.enqueue(*context);
                return project::AnalysisJobResult{(*context)->files.size(),
                                                  (*context)->functions.size()};
            });
    return *jobs.queue;
}

Response manager_required() { return error_response(detail::kManagerRequired, 501); }

// An exception that the Node route does not catch: the server answers with its plain 500.
[[noreturn]] void uncaught(const std::string& message) { throw std::runtime_error(message); }

bool truthy(const Json& value) {
    if (value.is_string()) return !value.get_ref<const std::string&>().empty();
    if (value.is_boolean()) return value.get<bool>();
    if (value.is_number()) return value.get<double>() != 0;
    return !value.is_null();
}

const Json* property(const Json& body, std::string_view key) {
    if (body.is_null()) uncaught("Cannot destructure property of null");
    return body.is_object() && body.contains(key) ? &body.at(key) : nullptr;
}

Response list_projects(const RouteRequest&, App& app) {
    if (app.manager()) return json_response(project::detail::list_json(*app.manager()));
    auto projects = Json::array();
    for (const auto& item : app.source().projects())
        projects.push_back(project::detail::project_json(item));
    const auto selected = app.source().selected();
    return json_response({{"projects", std::move(projects)},
                          {"selected", selected ? Json(*selected) : Json(nullptr)}});
}

Response analyze_jobs(const RouteRequest&, App& app) {
    if (!app.manager()) return manager_required();
    const auto& queue = analysis_queue(app);
    auto jobs = Json::array();
    for (const auto& job : queue.jobs()) jobs.push_back(project::encode(job));
    return json_response({{"jobs", std::move(jobs)}, {"active", queue.active()}});
}

Response add_project(const RouteRequest& request, App& app) {
    if (!app.manager()) return manager_required();
    const auto body = detail::json_body(request);
    if (!body) return error_response("invalid JSON body", 400);
    const auto* name = property(*body, "name");
    const auto* root = property(*body, "rootPath");
    const auto* write_root = property(*body, "knowledgeWriteRoot");
    if (!name || !truthy(*name) || !root || !truthy(*root))
        return error_response("name and rootPath are required", 400);
    if (!name->is_string() || !root->is_string() ||
        (write_root && truthy(*write_root) && !write_root->is_string()))
        uncaught("project fields must be strings");
    project::ProjectInput input;
    input.name = name->get<std::string>();
    input.root_path = root->get<std::string>();
    if (write_root && write_root->is_string())
        input.knowledge_write_root = write_root->get<std::string>();
    const auto added = app.manager()->add_project(input);
    if (!added) uncaught(added.error().message);
    const auto context = app.manager()->analyze_project(added->id);
    if (!context) uncaught(context.error().message);
    app.state<AnalysisJobs>().warmer.enqueue(*context);
    return json_response(
        {{"project", project::detail::project_json(*added)},
         {"analyzed",
          {{"files", (*context)->files.size()}, {"functions", (*context)->functions.size()}}}},
        201);
}

Response remove_project(const RouteRequest& request, App& app) {
    if (!app.manager()) return manager_required();
    const auto& id = request.param("id");
    const auto removed = app.manager()->remove_project(id);
    if (!removed) uncaught(removed.error().message);
    if (!*removed) return error_response("no such project \"" + id + "\"", 404);
    return json_response({{"removed", true}, {"id", id}});
}

project::ProjectResult<Json> spec_config(ProjectManager& manager, const std::string& id) {
    const auto status = manager.ensure_spec_config(id);
    if (!status) return Unexpected{status.error()};
    return project::detail::spec_config_json(*status, Json{{"projectId", id}});
}

Response read_spec_config(const RouteRequest& request, App& app) {
    if (!app.manager()) return manager_required();
    const auto id = app.manager()->resolve_id(request.param("id"));
    if (!id) return error_response(id.error().message, 404);
    const auto status = spec_config(*app.manager(), *id);
    if (!status) return error_response(status.error().message, 404);
    return json_response(*status);
}

bool blank(const Json& value) {
    return !value.is_string() ||
           lapilli::text::js_trim(value.get_ref<const std::string&>()).empty();
}

std::optional<std::string_view> invalid_spec_config(const Json* dirs, const Json* write_root) {
    if (dirs && !dirs->is_null() && !dirs->is_array())
        return "specDirs must be an array of dirs, or null to clear";
    if (dirs && dirs->is_array() && std::ranges::any_of(*dirs, blank))
        return "specDirs entries must be non-empty strings";
    if (write_root && !write_root->is_null() && blank(*write_root))
        return "knowledgeWriteRoot must be a non-empty directory, or null to clear";
    if (!dirs && !write_root) return "specDirs or knowledgeWriteRoot is required";
    return std::nullopt;
}

project::ProjectResult<Json> update_spec_config(ProjectManager& manager, const std::string& id,
                                                const Json* dirs, const Json* write_root) {
    if (dirs) {
        std::optional<std::vector<std::string>> paths;
        if (!dirs->is_null()) paths = dirs->get<std::vector<std::string>>();
        const auto updated = manager.update_spec_dirs(id, paths);
        if (!updated) return Unexpected{updated.error()};
    }
    if (write_root) {
        std::optional<std::string> path;
        if (!write_root->is_null()) path = write_root->get<std::string>();
        const auto updated = manager.update_knowledge_write_root(id, path);
        if (!updated) return Unexpected{updated.error()};
    }
    return spec_config(manager, id);
}

Response write_spec_config(const RouteRequest& request, App& app) {
    if (!app.manager()) return manager_required();
    const auto body = detail::json_body(request);
    if (!body) return error_response("invalid JSON body", 400);
    const auto* dirs = property(*body, "specDirs");
    const auto* write_root = property(*body, "knowledgeWriteRoot");
    if (const auto problem = invalid_spec_config(dirs, write_root))
        return error_response(*problem, 400);
    const auto id = app.manager()->resolve_id(request.param("id"));
    const auto status = id ? update_spec_config(*app.manager(), *id, dirs, write_root)
                           : project::ProjectResult<Json>{Unexpected{id.error()}};
    if (status) return json_response(*status);
    const auto& message = status.error().message;
    return error_response(message, detail::names_unknown_project(message) ? 404 : 400);
}

Response analyze_project(const RouteRequest& request, App& app) {
    if (!app.manager()) return manager_required();
    const auto id = app.manager()->resolve_id(request.param("id"));
    if (!id) return error_response(id.error().message, 404);
    const auto job = analysis_queue(app).enqueue(*id);
    return json_response({{"jobId", job.id},
                          {"projectId", job.project_id},
                          {"state", project::to_string(job.state)}},
                         202);
}
} // namespace

std::span<const RouteHandler> projects_routes() {
    static constexpr std::array kRoutes{
        RouteHandler{"GET", "/api/projects", list_projects},
        RouteHandler{"GET", "/api/analyze-jobs", analyze_jobs, true},
        RouteHandler{"POST", "/api/projects", add_project},
        RouteHandler{"DELETE", "/api/projects/:id", remove_project},
        RouteHandler{"GET", "/api/projects/:id/spec-config", read_spec_config},
        RouteHandler{"PUT", "/api/projects/:id/spec-config", write_spec_config},
        RouteHandler{"POST", "/api/projects/:id/analyze", analyze_project},
    };
    return kRoutes;
}
} // namespace anatomia::web
