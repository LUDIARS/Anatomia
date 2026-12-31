#include "map/bundle.hpp"
#include "project/map_sources.hpp"
#include "supply/plan/index.hpp"
#include "supply/plan/json.hpp"
#include "web/routes/app.hpp"

#include <lapilli/text.hpp>

#include <algorithm>
#include <array>
#include <stdexcept>

namespace anatomia::web {
namespace {
using lapilli::Json;

// The server answers an exception like Hono: 500 without its details.
template <class T, class E>
T require(Expected<T, E> result) {
    if (!result) throw std::runtime_error(result.error().message);
    return std::move(result).value();
}

const Json* field(const Json& body, const char* key) {
    const auto found = body.find(key);
    return found == body.end() ? nullptr : &*found;
}
bool is_flag(const Json& body, const char* key, bool value) {
    const auto* found = field(body, key);
    return found && found->is_boolean() && found->get<bool>() == value;
}

// The primary project and the additional ones of a cross-repository plan.
std::vector<std::string> requested_projects(const Json& body) {
    std::vector<std::string> out;
    if (const auto* project = field(body, "project"); project && project->is_string())
        out.push_back(project->get<std::string>());
    if (const auto* projects = field(body, "projects"); projects && projects->is_array())
        for (const auto& value : *projects)
            if (value.is_string()) out.push_back(value.get<std::string>());
    return out;
}

Response create(const RouteRequest& request, App& app) {
    auto* manager = app.manager();
    if (!manager) return error_response("plan requires manager mode", 501);
    const auto body = request.json();
    if (!body) return error_response("body must be JSON", 400);
    if (!body->is_object()) return error_response("body must be a JSON object", 400);
    const auto* text = field(*body, "task");
    const auto task =
        text && text->is_string() ? lapilli::text::js_trim(text->get<std::string>()) : "";
    if (task.empty()) return error_response("task is required", 400);

    auto requested = requested_projects(*body);
    supply::BuildPlanOptions options;
    options.no_llm = is_flag(*body, "llm", false);
    // The map runs before the projects are resolved, so that a request which names none still
    // gets one. An explicit project narrows the search instead.
    if (!is_flag(*body, "map", false)) {
        options.map_hints =
            require(supply::collect_map_hints(task, require(project::map_sources(*manager)),
                                              {.limit = std::nullopt, .projects = requested}));
        if (requested.empty()) requested = options.map_hints->projects;
    }
    // A search without a hit still makes a plan: its question has to reach the user.
    if (requested.empty() && (!options.map_hints || options.map_hints->questions.empty()))
        return error_response("project is required", 400);

    std::vector<supply::PlanRepo> repos;
    std::vector<supply::PlanRepository> targets;
    for (std::size_t at = 0; at < requested.size(); ++at) {
        if (std::ranges::contains(requested.begin(), requested.begin() + static_cast<long>(at),
                                  requested[at]))
            continue;
        const auto id = manager->resolve_id(requested[at]);
        const auto project = id ? manager->get(*id) : std::nullopt;
        if (!project) return error_response("no such project \"" + requested[at] + "\"", 404);
        repos.push_back({*id, project->root_path, require(manager->get_context(*id)),
                         project::effective_ontology_dir(*project), std::nullopt});
        targets.push_back({*id, project->root_path});
    }
    auto plan = require(supply::build_plan(task, repos, options));
    for (const auto& failure : require(supply::save_plan(plan, targets)).failed)
        plan.notes.push_back("plan を保存できませんでした (" + failure.path +
                             "): " + failure.reason);
    Json response{{"plan", supply::encode_plan(plan)}, {"markdown", supply::format_plan(plan)}};
    if (is_flag(*body, "okf", true)) response["okf"] = supply::format_plan_okf(plan);
    return json_response(response);
}

constexpr std::array kRoutes{RouteHandler{"POST", "/api/plan", create}};
} // namespace

std::span<const RouteHandler> plan_routes() { return kRoutes; }
} // namespace anatomia::web
