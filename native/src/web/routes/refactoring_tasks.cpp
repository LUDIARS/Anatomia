// @spec リファクタリング提案生成 + 調整タスク発行 (task sink)
#include "knowledge/application/manager_port.hpp"
#include "project/cache.hpp"
#include "web/routes/knowledge.hpp"
#include "web/routes/refactoring_task_sink.hpp"
#include "web_cache/store.hpp"

#include <algorithm>
#include <array>
#include <stdexcept>

namespace anatomia::web {
namespace {
using knowledge::RefactoringTask;
using lapilli::Json;

// The proposal of the prepared view with this id. A view of another shape is a plain 500.
const Json* find_proposal(const Json& envelope, const std::string& id) {
    if (!envelope.is_object() || !envelope.contains("data") || envelope.at("data").is_null())
        throw std::runtime_error("the prepared view holds no data");
    const auto& data = envelope.at("data");
    if (!data.is_object() || !data.contains("proposals") || !data.at("proposals").is_array())
        return nullptr;
    for (const auto& candidate : data.at("proposals")) {
        if (candidate.is_null())
            throw std::runtime_error("the prepared view holds a null proposal");
        if (candidate.is_object() && candidate.contains("proposalId") &&
            candidate.at("proposalId") == id)
            return &candidate;
    }
    return nullptr;
}

knowledge::KnowledgeResult<RefactoringTask> issue_task(project::ProjectManager& manager,
                                                       const std::string& project,
                                                       const Json& proposal) {
    auto port = knowledge::knowledge_port_from_manager(manager, project);
    if (!port) return Unexpected{port.error()};
    auto sink = detail::configured_refactoring_task_sink();
    if (!sink) return Unexpected{sink.error()};
    auto service = knowledge::RefactoringTaskService::create(std::move(*port), std::move(*sink));
    if (!service) return Unexpected{service.error()};
    return service->issue(proposal);
}

Response post_task(const RouteRequest& request, App& app) {
    if (!app.manager()) return error_response("refactoring tasks require manager mode", 501);
    const auto project = app.manager()->resolve_id(request.param("id"));
    if (!project) return error_response("unknown project", 404);
    const auto body = request.json();
    if (!body) return error_response("body must be JSON", 400);
    if (!body->is_object() || !body->contains("confirm") || body->at("confirm") != true)
        return error_response("human_confirmation_required: confirm must be true", 409);
    if (!body->contains("proposalId") || !body->at("proposalId").is_string())
        return error_response("proposalId must be a string", 400);
    constexpr std::string_view kView = "program-domain-view";
    const auto dir = app.manager()->cache().dir_for(*project);
    if (!dir) throw std::runtime_error(dir.error().message);
    const auto cached = web_cache::read_web_view(*dir, kView);
    if (!cached) return json_response({{"error", "not-prepared"}, {"view", kView}}, 409);
    const auto* proposal = find_proposal(*cached, body->at("proposalId").get<std::string>());
    if (!proposal) return error_response("proposal is not active", 409);
    // Do not expose sink URLs, local knowledge-log paths, or other adapter details through the
    // public HTTP response.
    const auto task = issue_task(*app.manager(), *project, *proposal);
    if (!task) return error_response("refactoring task issuance failed", 503);
    const bool open = task->status == knowledge::RefactoringTaskStatus::Open;
    return json_response({{"proposalId", proposal->at("proposalId")},
                          {"task", {{"id", task->id}, {"status", open ? "open" : "done"}}}});
}
} // namespace

std::span<const RouteHandler> refactoring_tasks_routes() {
    static constexpr std::array kRoutes{
        RouteHandler{"POST", "/api/projects/:id/refactoring-tasks", post_task},
    };
    return kRoutes;
}
} // namespace anatomia::web
