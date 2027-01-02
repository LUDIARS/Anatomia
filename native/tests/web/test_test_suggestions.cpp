#include "augur/plan.hpp"
#include "checkout.hpp"
#include "core/analyze.hpp"
#include "project/manager.hpp"
#include "project/paths.hpp"
#include "web/routes.hpp"
#include "web/routes/app.hpp"
#include "web/test_suggestions.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/json.hpp>
#include <lapilli/test/check.hpp>

#include <filesystem>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>

namespace {
namespace augur = anatomia::augur;
namespace web = anatomia::web;
namespace http = lapilli::http;
using lapilli::Json;

augur::PlanResult result_from(const Json& plan) {
    augur::PlanResult result{plan.at("ok").get<bool>(), plan.at("stdout").get<std::string>(),
                             plan.at("stderr").get<std::string>(), std::nullopt};
    if (!plan.at("exitCode").is_null()) result.exit_code = plan.at("exitCode").get<int>();
    return result;
}

http::ServerResponse ask(web::App& app, const Json& step, Json& sent) {
    auto& runner = app.state<web::TestSuggestionState>().runner;
    runner = nullptr;
    if (!step.at("plan").is_null()) {
        runner = [&](const std::string& cli, const Json& request) {
            LAPILLI_CHECK(cli.empty());
            sent.push_back(lapilli::json::stringify(request));
            return result_from(step.at("plan"));
        };
    }
    http::ServerRequest request;
    request.method = "POST";
    request.path = "/api/projects/" + step.at("id").get<std::string>() + "/test-suggestions";
    request.body = step.at("body").get<std::string>();
    try {
        return web::dispatch(web::match_route(request.method, request.path), request, &app);
    } catch (const std::runtime_error&) {
        // create_app() answers an escaped exception like Hono does.
        return http::ServerResponse::text(500, "Internal Server Error",
                                          "text/plain; charset=UTF-8");
    }
}

std::string masked(std::string text) {
    const auto base = std::filesystem::current_path();
    const auto augur_dir = lapilli::fs::to_utf8(base.parent_path() / "Augur");
    // JSON output contains an escaped spelling of the path on Windows.
    text = web::test::replace_all(std::move(text), lapilli::json::stringify(Json(augur_dir)),
                                  lapilli::json::stringify(Json("<AUGUR>")));
    // This diagnostic embeds the exact Node path rather than a JSON path value.
    const auto detail = [](const std::string& path) {
        return lapilli::json::stringify(Json("Augur CLI not found at " + path +
                                             "; set ANATOMIA_AUGUR_DIR to the Augur checkout"));
    };
    const auto cli = anatomia::project::path::join(augur_dir, "bin/augur.mjs");
    text = web::test::replace_all(std::move(text), detail(cli), detail("<AUGUR>/bin/augur.mjs"));
    return web::test::replace_all(std::move(text), lapilli::fs::to_utf8(base), "<CASE>");
}
} // namespace

constexpr auto kRoutes = "test suggestion requests, mandatory domains and Augur failures";
LAPILLI_TEST(kRoutes) {
    const auto golden = lapilli::json::parse(
        lapilli::fs::read_file_or_throw("test-suggestions.json", std::size_t{4} << 20));
    const auto& routes = golden.at("routes");
    const web::test::Checkout checkout;
    checkout.write_all(".", routes.at("inputs"));
    anatomia::project::ProjectManagerOptions options;
    options.home_dir = "home";
    auto manager = anatomia::project::ProjectManager::load(std::move(options));
    LAPILLI_CHECK(manager);
    web::App app{web::ContextSource(*manager)};
    auto context = manager->get_context("plain");
    LAPILLI_CHECK(context);
    web::App single{web::ContextSource(*context)};
    for (const auto& step : routes.at("steps")) {
        const auto id = step.at("id").get<std::string>();
        auto sent = Json::array();
        const auto response = ask(id == "single" ? single : app, step, sent);
        const auto text = masked(response.body);
        if (text != step.at("text").get<std::string>() ||
            response.status != step.at("status").get<int>())
            throw lapilli::test::Failure(id + " " + step.at("body").get<std::string>() +
                                         "\nNative: " + std::to_string(response.status) + " " +
                                         text + "\nNode:   " + step.at("text").get<std::string>());
        LAPILLI_CHECK_EQ(http::header_value(response.headers, "content-type").value_or(""),
                         step.at("type").get<std::string>());
        LAPILLI_CHECK_EQ(lapilli::json::stringify(sent), lapilli::json::stringify(step.at("sent")));
    }
    std::cout << "  " << routes.at("steps").size() << " requests\n";
}
