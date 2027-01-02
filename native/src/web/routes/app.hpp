#pragma once

#include "common/expected.hpp"
#include "common/external_wait.hpp"
#include "project/manager.hpp"

#include <lapilli/http/server.hpp>
#include <lapilli/json.hpp>

#include <any>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <typeindex>
#include <vector>

namespace anatomia::web {

using Response = lapilli::http::ServerResponse;

// Resolves contexts from either the registry or one already analyzed repository, like
// webContextSourceFrom() in src/adapters/web/context.ts.
class ContextSource {
public:
    using Context = project::ProjectManager::Context;

    // Borrow a registry which outlives every request and background job.
    explicit ContextSource(project::ProjectManager& manager) : manager_(&manager) {}
    // Keep a single immutable analysis with no registry behind it.
    explicit ContextSource(Context single);

    // Null in single-context mode, where routes that need the registry answer 501.
    [[nodiscard]] project::ProjectManager* manager() const noexcept { return manager_; }
    [[nodiscard]] project::ProjectResult<Context> resolve(std::optional<std::string_view> id) const;
    [[nodiscard]] project::ProjectResult<project::SummaryCounts> summary(
        std::optional<std::string_view> id, bool stale = false) const;
    // List the registry, or the single synthetic entry.
    [[nodiscard]] std::vector<project::Project> projects() const;
    // Look up a real registry entry. Single-context mode has none.
    [[nodiscard]] std::optional<project::Project> registered(
        std::optional<std::string_view> id) const;
    [[nodiscard]] std::optional<std::string> selected() const;
    [[nodiscard]] project::ProjectResult<std::string> fingerprint(
        std::optional<std::string_view> id) const;
    [[nodiscard]] project::ProjectResult<lapilli::Json> cached_artifact(
        std::optional<std::string_view> id, std::string_view name,
        const project::ProjectManager::ArtifactBuilder& build) const;

private:
    project::ProjectManager* manager_ = nullptr;
    Context single_;
    std::string single_id_;
};

// State shared by the routes of one server. Requests come from several threads and hold gate(), so
// that one at a time uses the source. A request gives the gate up in an ExternalWait: read shared
// state again after a call that can wait for a model or another service. A route which starts a
// thread must hold a ServingLock on gate() while that thread uses the source.
class App {
public:
    explicit App(ContextSource source) : source_(std::move(source)) {}
    App(const App&) = delete;
    App& operator=(const App&) = delete;
    App(App&&) = delete;
    App& operator=(App&&) = delete;
    ~App() = default;

    [[nodiscard]] const ContextSource& source() const noexcept { return source_; }
    [[nodiscard]] project::ProjectManager* manager() const noexcept { return source_.manager(); }
    [[nodiscard]] std::mutex& gate() noexcept { return gate_; }

    // Own one T per server, built on first use: queues, caches, resolved providers. Tests
    // install a replacement before the first request. The reference stays valid.
    template <class T>
    [[nodiscard]] T& state() {
        const std::scoped_lock lock(state_mutex_);
        auto& slot = state_[typeid(T)];
        if (!slot.has_value()) slot = std::make_shared<T>();
        return *std::any_cast<std::shared_ptr<T>&>(slot);
    }
    template <class T>
    void install(std::shared_ptr<T> value) {
        const std::scoped_lock lock(state_mutex_);
        state_[typeid(T)] = std::move(value);
    }

private:
    ContextSource source_;
    std::mutex gate_;
    std::mutex state_mutex_;
    std::map<std::type_index, std::any> state_;
};

// A matched request. The views borrow the request for the duration of the handler.
struct RouteRequest {
    const lapilli::http::ServerRequest& http;
    // The template that matched, such as "/api/projects/:id".
    std::string_view route;
    // Captured segments after decodeURIComponent, by name without the colon.
    std::map<std::string, std::string, std::less<>> params;

    // The captured segment. An unknown name is a programming error and throws.
    [[nodiscard]] const std::string& param(std::string_view name) const;
    // The first value of a query key, decoded like Hono's c.req.query(): "+" is a space.
    [[nodiscard]] std::optional<std::string> query(std::string_view name) const;
    // Parse the body like `await c.req.json().catch(() => null)`. Malformed text is nullopt.
    [[nodiscard]] std::optional<lapilli::Json> json() const;
};

struct RouteHandler {
    std::string_view method;
    std::string_view path;
    Response (*invoke)(const RouteRequest&, App&);
    // Reads only state with a lock of its own, so it answers while a background job holds gate().
    bool ungated = false;
};

// c.json(value, status): compact JSON.stringify output with Hono's content type.
[[nodiscard]] Response json_response(const lapilli::Json& value, int status = 200);
// c.json({ error: message }, status)
[[nodiscard]] Response error_response(std::string_view message, int status);
// c.html(text)
[[nodiscard]] Response html_response(std::string text);

// One table per file of src/adapters/web/routes/, in the same mounting order. Each
// routes/<name>.cpp defines its own. Leave a route out of the table until it works: the server
// answers 501.
[[nodiscard]] std::span<const RouteHandler> projects_routes();
[[nodiscard]] std::span<const RouteHandler> domain_organization_routes();
[[nodiscard]] std::span<const RouteHandler> analysis_routes();
[[nodiscard]] std::span<const RouteHandler> spec_links_routes();
[[nodiscard]] std::span<const RouteHandler> branch_routes();
[[nodiscard]] std::span<const RouteHandler> domain_view_routes();
[[nodiscard]] std::span<const RouteHandler> source_view_routes();
[[nodiscard]] std::span<const RouteHandler> integral_routes();
[[nodiscard]] std::span<const RouteHandler> patterns_routes();
[[nodiscard]] std::span<const RouteHandler> screens_routes();
[[nodiscard]] std::span<const RouteHandler> web_cache_routes();
[[nodiscard]] std::span<const RouteHandler> refactoring_tasks_routes();
[[nodiscard]] std::span<const RouteHandler> adjust_routes();
[[nodiscard]] std::span<const RouteHandler> test_suggestions_routes();
[[nodiscard]] std::span<const RouteHandler> plan_routes();
[[nodiscard]] std::span<const RouteHandler> domain_map_routes();
[[nodiscard]] std::span<const RouteHandler> flow_routes();
[[nodiscard]] std::span<const RouteHandler> cache_routes();
[[nodiscard]] std::span<const RouteHandler> cost_routes();
[[nodiscard]] std::span<const RouteHandler> harness_routes();
// /api/graph, /api/metrics, /api/domains and /api/trace/* from src/adapters/web/server.ts.
[[nodiscard]] std::span<const RouteHandler> data_routes();

// Run the handler for a template and a decoded path, or return nullopt while it is not ported.
[[nodiscard]] std::optional<Response> invoke_route(std::string_view method, std::string_view route,
                                                   const lapilli::http::ServerRequest& request,
                                                   App& app);

} // namespace anatomia::web
