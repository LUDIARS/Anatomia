#include "core/analyze.hpp"
#include "mcp/registry.hpp"
#include "project/cache.hpp"
#include "project/manager.hpp"
#include "support.hpp"
#include "web/routes.hpp"
#include "web/routes/app.hpp"

#include <memory>
#include <optional>

namespace anatomia::tests::web_cache {
namespace {

// The registry of 03-web-cache-locator.mjs: "demo" is prepared, "empty" is not.
project::ProjectManager prepared_manager(const Scratch& scratch, const Json& files) {
    auto projects = Json::array();
    for (const std::string id : {"demo", "empty"})
        projects.push_back({{"id", id},
                            {"name", id},
                            {"rootPath", scratch.file("repo")},
                            {"addedAt", "2026-01-02T03:04:05.000Z"}});
    const auto home = scratch.file("home");
    lapilli::fs::write_file(
        lapilli::fs::from_utf8(home + "/projects.json"),
        lapilli::json::stringify(
            {{"version", 1}, {"selected", "demo"}, {"projects", std::move(projects)}}));
    auto manager = project::ProjectManager::load({home, {}});
    if (!manager) throw lapilli::test::Failure(manager.error().message);
    const auto cache = manager->cache().dir_for("demo");
    LAPILLI_CHECK(cache.has_value());
    for (const auto& [name, text] : files.items())
        lapilli::fs::write_file(lapilli::fs::from_utf8(*cache + "/domain-locator/" + name),
                                text.get<std::string>());
    return std::move(*manager);
}

constexpr auto kRoutes = "the map routes answer and refuse like Node";
LAPILLI_TEST(kRoutes) {
    const auto data = golden("locator.json");
    const Scratch scratch;
    auto manager = prepared_manager(scratch, data.at("files"));
    web::App managed{web::ContextSource{manager}};
    web::App single{web::ContextSource{std::make_shared<const core::AnalysisContext>()}};
    for (const auto& row : data.at("http")) {
        lapilli::http::ServerRequest request;
        request.method = "GET";
        request.target = str(row, "target");
        const auto question = request.target.find('?');
        request.path = request.target.substr(0, question);
        if (question != std::string::npos) request.query = request.target.substr(question + 1);
        const auto route = web::match_route(request.method, request.path);
        const auto response = web::invoke_route(request.method, route.path, request,
                                                row.at("manager") == true ? managed : single);
        LAPILLI_CHECK(response.has_value());
        LAPILLI_CHECK_EQ(response->status, row.at("status").get<int>());
        LAPILLI_CHECK_EQ(response->body, lapilli::json::stringify(row.at("body")));
    }
}

constexpr auto kTools = "the map tools answer and refuse like Node";
LAPILLI_TEST(kTools) {
    const auto data = golden("locator.json");
    const Scratch scratch;
    auto manager = prepared_manager(scratch, data.at("files"));
    core::AnalysisContext analysis;
    const mcp::ToolContext managed{nullptr, &manager};
    const mcp::ToolContext single{&analysis, nullptr};
    for (const auto& row : data.at("tools")) {
        const auto* tool = mcp::find_tool(str(row, "tool"));
        LAPILLI_CHECK(tool != nullptr);
        const auto result =
            tool->invoke(row.at("manager") == true ? managed : single, row.at("args"));
        LAPILLI_CHECK_EQ(result.has_value(), row.contains("result"));
        if (result)
            LAPILLI_CHECK_EQ(lapilli::json::stringify(*result),
                             lapilli::json::stringify(row.at("result")));
        else
            LAPILLI_CHECK_EQ(result.error().message, str(row, "error"));
    }
}
} // namespace
} // namespace anatomia::tests::web_cache
