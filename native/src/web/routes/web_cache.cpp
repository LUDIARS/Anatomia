#include "domains/core/card.hpp"
#include "domains/core/error.hpp"
#include "project/cache.hpp"
#include "project/job_queue.hpp"
#include "project/profile.hpp"
#include "providers/index.hpp"
#include "web/routes/app.hpp"
#include "web_cache/domain_locator_store.hpp"
#include "web_cache/prepare.hpp"
#include "web_cache/search.hpp"
#include "web_cache/store.hpp"

#include <lapilli/js_math.hpp>
#include <lapilli/process.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <array>
#include <memory>
#include <stdexcept>
#include <utility>

namespace anatomia::web {
namespace {
using lapilli::Json;
using project::JobQueue;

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

// One serial queue per server. Its thread is joined before the app gives up the manager.
struct PrepareJobs {
    std::unique_ptr<JobQueue> queue;
};

JobQueue& prepare_queue(App& app) {
    auto& jobs = app.state<PrepareJobs>();
    if (!jobs.queue)
        jobs.queue = std::make_unique<JobQueue>(
            "job",
            [&app](const std::string& id,
                   const JobQueue::SetPhase& set_phase) -> Expected<Json, std::string> {
                auto result =
                    web_cache::prepare_web_cache(*app.manager(), app.gate(), id, set_phase);
                if (!result) return Unexpected{std::move(result.error().message)};
                return std::move(*result);
            });
    return *jobs.queue;
}

Response unknown_project(const RouteRequest& request) {
    return error_response("no such project \"" + request.param("id") + "\"", 404);
}
Response manager_required() { return error_response("web cache requires manager mode", 501); }

Response prepare(const RouteRequest& request, App& app) {
    if (app.manager() == nullptr) return manager_required();
    const auto id = app.manager()->resolve_id(request.param("id"));
    if (!id) return unknown_project(request);
    const auto job = prepare_queue(app).enqueue(*id);
    return json_response({{"jobId", job.id},
                          {"projectId", job.project_id},
                          {"state", project::to_string(job.state)}},
                         202);
}

Response prepare_jobs(const RouteRequest&, App& app) {
    if (app.manager() == nullptr) return manager_required();
    const auto& queue = prepare_queue(app);
    auto jobs = Json::array();
    for (const auto& job : queue.jobs()) jobs.push_back(project::encode(job));
    return json_response({{"jobs", std::move(jobs)}, {"active", queue.active()}});
}

// The cache directory of the project, by id or by the selected project, or the refusal.
Expected<std::string, Response> web_dir(const RouteRequest& request, App& app) {
    if (app.manager() == nullptr) return Unexpected{manager_required()};
    const auto id = app.manager()->resolve_id(request.param("id"));
    if (!id) return Unexpected{unknown_project(request)};
    auto dir = app.manager()->cache().dir_for(*id);
    if (!dir) throw std::runtime_error(dir.error().message);
    return std::move(*dir);
}

Response not_prepared(std::string_view view) {
    return json_response({{"error", "not-prepared"}, {"view", view}}, 409);
}

Response manifest(const RouteRequest& request, App& app) {
    const auto dir = web_dir(request, app);
    if (!dir) return dir.error();
    const auto stored = web_cache::read_web_manifest(*dir);
    if (!stored) return json_response({{"prepared", false}});
    Json body = {{"prepared", true}};
    for (const auto& [key, value] : stored->items()) body[key] = value;
    // Without a current fingerprint the prepared data counts as fresh.
    const auto id = app.manager()->resolve_id(request.param("id"));
    const auto current = web_cache::source_fingerprint(*app.manager(), *id);
    body["stale"] = current && stored->at("fingerprint") != Json(*current);
    return json_response(body);
}

// The envelope of a prepared file without the fields that only the store reads.
Response envelope(std::string_view view, const Json& stored) {
    Json body = {{"view", view}};
    for (const auto* key : {"preparedAt", "fingerprint", "data"})
        if (stored.contains(key)) body[key] = stored.at(key);
    return json_response(body);
}

Response graph_slice(const RouteRequest& request, App& app) {
    if (app.manager() == nullptr) return manager_required();
    const auto& mode = request.param("mode");
    const auto& key = request.param("key");
    if (mode != "function" && mode != "class")
        return error_response("unknown graph mode \"" + mode + "\"", 404);
    const auto dir = web_dir(request, app);
    if (!dir) return dir.error();
    const auto view =
        mode == "function" ? project::GraphViewMode::Function : project::GraphViewMode::Class;
    const auto stored = web_cache::read_web_graph_slice(*dir, view, key);
    if (!stored)
        return json_response(
            {{"error", "not-prepared"}, {"view", "graph-slice"}, {"mode", mode}, {"key", key}},
            409);
    return envelope("graph-slice", *stored);
}

Response web_view(const RouteRequest& request, App& app) {
    if (app.manager() == nullptr) return manager_required();
    const auto& view = request.param("view");
    if (std::ranges::find(web_cache::kViews, view) == web_cache::kViews.end())
        return error_response("unknown view \"" + view + "\"", 404);
    const auto dir = web_dir(request, app);
    if (!dir) return dir.error();
    const auto stored = web_cache::read_web_view(*dir, view);
    return stored ? envelope(view, *stored) : not_prepared(view);
}

// The data of one prepared view, or the refusal. A tab never starts a derivation.
Expected<Json, Response> view_data(const RouteRequest& request, App& app, std::string_view view) {
    const auto dir = web_dir(request, app);
    if (!dir) return Unexpected{dir.error()};
    auto stored = web_cache::read_web_view(*dir, view);
    if (!stored) return Unexpected{not_prepared(view)};
    return std::move(stored->at("data"));
}

Response only_data(const RouteRequest& request, App& app, std::string_view view) {
    const auto data = view_data(request, app, view);
    return data ? json_response(*data) : data.error();
}
Response scene_view(const RouteRequest& request, App& app) {
    return only_data(request, app, "scene-view");
}
Response entrypoint_graph(const RouteRequest& request, App& app) {
    return only_data(request, app, "entrypoint-view");
}
Response business_domain_view(const RouteRequest& request, App& app) {
    return only_data(request, app, "business-domain-view");
}
Response program_domain_view(const RouteRequest& request, App& app) {
    return only_data(request, app, "program-domain-view");
}

// The rows of a payload list for which the predicate holds.
template <class Keep>
Json rows_of(const Json& payload, std::string_view name, Keep keep) {
    auto rows = Json::array();
    for (const auto& row : payload.at(name))
        if (keep(row)) rows.push_back(row);
    return rows;
}

// The reach of one entry, filtered out of the prepared graph.
Response entrypoint_tree(const RouteRequest& request, App& app) {
    const auto data = view_data(request, app, "entrypoint-view");
    if (!data) return data.error();
    const auto& id = request.param("entryId");
    const auto lists_entry = [&](const char* field) {
        return [&id, field](const Json& row) {
            return std::ranges::find(row.at(field), Json(id)) != row.at(field).end();
        };
    };
    const auto& entries = data->at("entries");
    const auto entry =
        std::ranges::find_if(entries, [&](const Json& row) { return row.at("id") == id; });
    if (entry == entries.end()) return error_response("no such entry \"" + id + "\"", 404);
    return json_response({{"entry", *entry},
                          {"nodes", rows_of(*data, "nodes", lists_entry("reachedFrom"))},
                          {"edges", rows_of(*data, "edges", lists_entry("onTreeOf"))},
                          {"diagnostics", rows_of(*data, "diagnostics", [&](const Json& row) {
                               return row.contains("entryId") && row.at("entryId") == id;
                           })}});
}

// The model of the corpus search, resolved from the environment on first use. Node resolves it at
// startup and refuses to start with a wrong setting. Here only the search reports it.
struct SearchModel {
    providers::ProviderResult<providers::Providers> providers = resolve();

private:
    static providers::ProviderResult<providers::Providers> resolve() {
        auto config = providers::env_config();
        if (!config) return Unexpected{config.error()};
        const auto model = lapilli::process::env_get(lapilli::process::current_environment(),
                                                     "ANATOMIA_SEARCH_MODEL")
                               .value_or("");
        config->llm_model = model.empty() ? "haiku" : model;
        return providers::resolve_providers(*config);
    }
};

constexpr std::string_view kSearchNeedsModel =
    "search requires a real LLM. LUDIARS runs the claude CLI (claude -p, no API key) — "
    "ensure `claude` is on PATH, or set ANATOMIA_LLM_BACKEND to a non-stub backend. "
    "The offline stub does not support search (no substring fallback).";

Response search(const RouteRequest& request, App& app) {
    if (app.manager() == nullptr) return manager_required();
    const auto& resolved = app.state<SearchModel>().providers;
    if (!resolved) return error_response(resolved.error().message, 500);
    const auto& model = *resolved;
    if (model.llm_model_id == "stub-llm") return error_response(kSearchNeedsModel, 501);
    const auto dir = web_dir(request, app);
    if (!dir) return dir.error();
    const auto body = request.json();
    if (!body) return error_response("body must be JSON { query }", 400);
    // Reading a field of null throws past the handler in Node.
    if (body->is_null()) throw std::runtime_error("null request body");
    const auto query = body->is_object() && body->contains("query") && body->at("query").is_string()
                           ? body->at("query").get<std::string>()
                           : std::string{};
    if (lapilli::text::js_trim(query).empty())
        return error_response("missing query (non-empty string)", 400);
    const auto stored = web_cache::read_web_view(*dir, "search-corpus");
    if (!stored) return not_prepared("search-corpus");
    const domains::LLMClient llm =
        [&model](std::string_view prompt) -> Expected<std::string, domains::DomainDiagnostic> {
        auto answer = model.llm(prompt);
        if (answer) return std::move(*answer);
        return Unexpected{domains::DomainDiagnostic{domains::DomainError::CompletionFailed,
                                                    std::move(answer.error().message)}};
    };
    try {
        return json_response(web_cache::search_corpus(stored->at("data"), query, llm));
    } catch (const std::exception& error) {
        return error_response(error.what(), 500);
    }
}

constexpr std::array kRoutes{
    RouteHandler{"POST", "/api/projects/:id/prepare-web-cache", prepare},
    RouteHandler{"GET", "/api/prepare-jobs", prepare_jobs, true},
    RouteHandler{"GET", "/api/projects/:id/map/domains", map_domains},
    RouteHandler{"GET", "/api/projects/:id/map/functions/:domainId", map_functions},
    RouteHandler{"GET", "/api/projects/:id/map/function/:anchor", map_function},
    RouteHandler{"GET", "/api/projects/:id/web/manifest", manifest},
    RouteHandler{"POST", "/api/projects/:id/web/search", search},
    RouteHandler{"GET", "/api/projects/:id/web/graph-slice/:mode/:key", graph_slice},
    RouteHandler{"GET", "/api/projects/:id/web/:view", web_view},
    RouteHandler{"GET", "/api/projects/:id/scene-view", scene_view},
    RouteHandler{"GET", "/api/projects/:id/entrypoint-graph", entrypoint_graph},
    RouteHandler{"GET", "/api/projects/:id/entrypoint-graph/:entryId", entrypoint_tree},
    RouteHandler{"GET", "/api/projects/:id/business-domain-view", business_domain_view},
    RouteHandler{"GET", "/api/projects/:id/program-domain-view", program_domain_view},
};
} // namespace

std::span<const RouteHandler> web_cache_routes() { return kRoutes; }

} // namespace anatomia::web
