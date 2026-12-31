#include "core/analyze.hpp"
#include "project/cache.hpp"
#include "project/manager.hpp"
#include "support.hpp"
#include "web/routes.hpp"
#include "web/routes/app.hpp"

#include <cstdlib>
#include <future>
#include <memory>
#include <stdexcept>

namespace anatomia::tests::web_cache {
namespace {
void set_environment(const char* name, const char* value) {
#ifdef _WIN32
    LAPILLI_CHECK_EQ(::_putenv_s(name, value), 0);
#else
    LAPILLI_CHECK_EQ(::setenv(name, value, 1), 0);
#endif
}

// The registry of 03-web-cache-routes.mjs: "demo" is prepared, "empty" is not.
struct Fixture {
    explicit Fixture(const Json& files) : home(scratch.file("home")) {
        std::filesystem::create_directories(lapilli::fs::from_utf8(scratch.file("repo")));
        auto projects = Json::array();
        for (const std::string id : {"demo", "empty"})
            projects.push_back({{"id", id},
                                {"name", id},
                                {"rootPath", scratch.file("repo")},
                                {"addedAt", "2026-01-02T03:04:05.000Z"}});
        lapilli::fs::write_file(
            lapilli::fs::from_utf8(home + "/projects.json"),
            lapilli::json::stringify(
                {{"version", 1}, {"selected", "demo"}, {"projects", std::move(projects)}}));
        auto loaded = project::ProjectManager::load({home, {}});
        if (!loaded) throw lapilli::test::Failure(loaded.error().message);
        manager = std::make_unique<project::ProjectManager>(std::move(*loaded));
        for (const auto& [name, text] : files.items()) write(name, text.get<std::string>());
    }
    void write(const std::string& name, std::string_view text) {
        const auto cache = manager->cache().dir_for("demo");
        LAPILLI_CHECK(cache.has_value());
        lapilli::fs::write_file(lapilli::fs::from_utf8(*cache + "/web/" + name), text);
    }

    Scratch scratch;
    std::string home;
    std::unique_ptr<project::ProjectManager> manager;
};

std::pair<int, std::string> ask(web::App& app, const std::string& method, const std::string& target,
                                std::string body) {
    lapilli::http::ServerRequest request;
    request.method = method;
    request.target = target;
    request.path = target;
    request.body = std::move(body);
    const auto route = web::match_route(method, target);
    try {
        const auto response = web::invoke_route(method, route.path, request, app);
        LAPILLI_CHECK(response.has_value());
        return {response->status, response->body};
    } catch (const std::runtime_error&) {
        // The server answers an exception of a handler this way.
        return {500, "Internal Server Error"};
    }
}

void check(web::App& app, const Json& rows) {
    for (const auto& row : rows) {
        const auto [status, body] = ask(app, str(row, "method"), str(row, "target"),
                                        row.contains("body") ? str(row, "body") : std::string{});
        LAPILLI_CHECK_EQ(str(row, "target") + " " + body,
                         str(row, "target") + " " + str(row, "answer"));
        LAPILLI_CHECK_EQ(status, row.at("status").get<int>());
    }
}

constexpr auto kPrepared = "The routes over a prepared cache answer and refuse like Node";
LAPILLI_TEST(kPrepared) {
    const auto data = golden("routes.json");
    Fixture fixture{data.at("files")};
    // No model answers at this address, as in the recorder.
    set_environment("ANATOMIA_LLM_BACKEND", "anthropic");
    set_environment("ANATOMIA_SEARCH_MODEL", "claude-opus-4-8");
    set_environment("ANTHROPIC_API_KEY", "fixture-only");
    set_environment("ANTHROPIC_BASE_URL", "http://127.0.0.1:9");
    web::App app{web::ContextSource{*fixture.manager}};
    check(app, data.at("requests"));
    for (const auto* name : {"manifest.json", "scene-view.json"})
        fixture.write(name, R"({"version":5})");
    check(app, data.at("outdated"));

    set_environment("ANATOMIA_LLM_BACKEND", "stub");
    web::App stub{web::ContextSource{*fixture.manager}};
    check(stub, data.at("stub"));
    web::App single{web::ContextSource{std::make_shared<const core::AnalysisContext>()}};
    check(single, data.at("single"));
}

constexpr auto kPolling = "The queue is readable while a job holds the project manager";
LAPILLI_TEST(kPolling) {
    const Fixture fixture{Json::object()};
    web::App app{web::ContextSource{*fixture.manager}};
    const std::scoped_lock busy(app.gate());
    auto answer =
        std::async(std::launch::async, [&app] { return ask(app, "GET", "/api/prepare-jobs", ""); });
    LAPILLI_CHECK(answer.wait_for(std::chrono::seconds{20}) == std::future_status::ready);
    LAPILLI_CHECK_EQ(answer.get().second, R"({"jobs":[],"active":false})");
}
} // namespace
} // namespace anatomia::tests::web_cache
