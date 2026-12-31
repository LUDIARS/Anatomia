#include "web/routes/app.hpp"

#include "project/cache.hpp"
#include "project/registry.hpp"

#include <lapilli/url.hpp>

#include <algorithm>
#include <array>
#include <stdexcept>
#include <utility>

namespace anatomia::web {
namespace {
// The last non-empty segment of the repository path names the synthetic project.
std::string single_project_id(std::string_view repo) {
    while (repo.ends_with('/') || repo.ends_with('\\')) repo.remove_suffix(1);
    const auto separator = repo.find_last_of("/\\");
    const auto tail = separator == std::string_view::npos ? repo : repo.substr(separator + 1);
    const auto id = project::slug(tail.empty() ? "project" : tail);
    return id && !id->empty() ? *id : "project";
}

std::vector<std::string_view> segments(std::string_view path) {
    std::vector<std::string_view> result;
    for (;;) {
        const auto slash = path.find('/');
        result.push_back(path.substr(0, slash));
        if (slash == std::string_view::npos) return result;
        path.remove_prefix(slash + 1);
    }
}

using Table = std::span<const RouteHandler> (*)();
constexpr std::array<Table, 21> kTables{projects_routes,
                                        domain_organization_routes,
                                        analysis_routes,
                                        spec_links_routes,
                                        branch_routes,
                                        domain_view_routes,
                                        source_view_routes,
                                        integral_routes,
                                        patterns_routes,
                                        screens_routes,
                                        web_cache_routes,
                                        refactoring_tasks_routes,
                                        adjust_routes,
                                        test_suggestions_routes,
                                        plan_routes,
                                        domain_map_routes,
                                        flow_routes,
                                        cache_routes,
                                        cost_routes,
                                        harness_routes,
                                        data_routes};
} // namespace

ContextSource::ContextSource(Context single)
    : single_(std::move(single)), single_id_(single_project_id(single_->repo_path)) {}

project::ProjectResult<ContextSource::Context> ContextSource::resolve(
    std::optional<std::string_view> id) const {
    if (!manager_) return single_;
    return manager_->get_context(id);
}

project::ProjectResult<project::SummaryCounts> ContextSource::summary(
    std::optional<std::string_view> id, bool stale) const {
    if (!manager_) return project::summarize(*single_);
    return manager_->summary(id, stale);
}

std::vector<project::Project> ContextSource::projects() const {
    if (manager_) return manager_->list();
    project::Project only;
    only.id = single_id_;
    only.name = single_id_;
    only.root_path = single_->repo_path;
    return {std::move(only)};
}

std::optional<project::Project> ContextSource::registered(
    std::optional<std::string_view> id) const {
    if (!manager_) return std::nullopt;
    const auto resolved = manager_->resolve_id(id);
    return resolved ? manager_->get(*resolved) : std::nullopt;
}

std::optional<std::string> ContextSource::selected() const {
    if (!manager_) return single_id_;
    return manager_->selected();
}

project::ProjectResult<std::string> ContextSource::fingerprint(
    std::optional<std::string_view> id) const {
    if (!manager_) return std::string("nofp");
    return manager_->fingerprint(id);
}

project::ProjectResult<lapilli::Json> ContextSource::cached_artifact(
    std::optional<std::string_view> id, std::string_view name,
    const project::ProjectManager::ArtifactBuilder& build) const {
    if (!manager_) return build(*single_);
    return manager_->cached_artifact(id, name, build);
}

const std::string& RouteRequest::param(std::string_view name) const {
    const auto found = params.find(name);
    if (found == params.end()) throw std::logic_error("unknown route parameter");
    return found->second;
}

std::optional<std::string> RouteRequest::query(std::string_view name) const {
    return lapilli::url::query_get(lapilli::url::parse_query(http.query), name);
}

std::optional<lapilli::Json> RouteRequest::json() const {
    try {
        return lapilli::json::parse(http.body);
    } catch (const lapilli::json::JsonError&) {
        return std::nullopt;
    }
}

Response json_response(const lapilli::Json& value, int status) {
    return Response::text(status, lapilli::json::stringify(value), "application/json");
}

Response error_response(std::string_view message, int status) {
    return json_response(lapilli::Json{{"error", message}}, status);
}

Response html_response(std::string text) {
    return Response::text(200, std::move(text), "text/html; charset=UTF-8");
}

std::optional<Response> invoke_route(std::string_view method, std::string_view route,
                                     const lapilli::http::ServerRequest& request, App& app) {
    const auto verb = method == "HEAD" ? "GET" : method;
    for (const auto table : kTables) {
        const auto handlers = table();
        const auto found = std::ranges::find_if(handlers, [&](const RouteHandler& handler) {
            return handler.method == verb && handler.path == route;
        });
        if (found == handlers.end()) continue;
        RouteRequest matched{.http = request, .route = found->path, .params = {}};
        const auto names = segments(found->path);
        const auto values = segments(request.path);
        // The caller has matched both, so the lengths agree.
        for (std::size_t i = 0; i < names.size() && i < values.size(); ++i)
            if (names.at(i).starts_with(':'))
                matched.params.emplace(names.at(i).substr(1),
                                       lapilli::url::percent_decode(values.at(i)));
        const std::scoped_lock lock(app.gate());
        return found->invoke(matched, app);
    }
    return std::nullopt;
}

} // namespace anatomia::web
