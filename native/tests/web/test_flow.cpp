#include "cache/store.hpp"
#include "checkout.hpp"
#include "common/environment.hpp"
#include "core/analyze.hpp"
#include "domains/core/error.hpp"
#include "project/manager.hpp"
#include "web/flow_draft.hpp"
#include "web/routes.hpp"
#include "web/routes/app.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/json.hpp>
#include <lapilli/test/check.hpp>

#include <cstdint>
#include <filesystem>
#include <iostream>
#include <memory>
#include <optional>
#include <string>
#include <utility>

namespace {
namespace web = anatomia::web;
namespace http = lapilli::http;
namespace disk = std::filesystem;
using anatomia::Expected;
using anatomia::Unexpected;
using lapilli::Json;

const Json& golden() {
    static const Json kData = [] {
        const auto host = anatomia::read_environment_variable("ANATOMIA_FLOW_FIXTURE_ORACLE");
        return lapilli::json::parse(lapilli::fs::read_file_or_throw(
            lapilli::fs::from_utf8(host.value_or("flow.json")), 4U << 20));
    }();
    return kData;
}

// Replace what Node masked: stored times and the tree fingerprint, which covers file times.
std::string mask(std::string text) {
    constexpr std::string_view kShape = "0000-00-00T00:00:00.000Z";
    for (std::size_t at = 0; at + kShape.size() <= text.size(); ++at) {
        bool matches = true;
        for (std::size_t i = 0; matches && i < kShape.size(); ++i) {
            const char unit = text.at(at + i);
            matches = kShape.at(i) == '0' ? unit >= '0' && unit <= '9' : unit == kShape.at(i);
        }
        if (matches) text.replace(at, kShape.size(), "<TIME>");
    }
    constexpr std::string_view kTree = "\"lastFingerprint\": \"";
    for (auto at = text.find(kTree); at != std::string::npos; at = text.find(kTree, at + 1))
        text.replace(at + kTree.size(), 32, "<TREE>");
    return text;
}

// The scripted model and transport for one request, with what they were asked.
struct Script {
    const Json* step = nullptr;
    Json prompts = Json::array();
    Json requests = Json::array();

    Expected<std::string, anatomia::domains::DomainDiagnostic> reply(std::string_view prompt) {
        const auto index = prompts.size();
        prompts.push_back(prompt);
        if (!step->contains("replies") || index >= step->at("replies").size())
            return std::string("[]");
        const auto& answer = step->at("replies").at(index);
        if (answer.is_string()) return answer.get<std::string>();
        return Unexpected(
            anatomia::domains::DomainDiagnostic{anatomia::domains::DomainError::CompletionFailed,
                                                answer.at("error").get<std::string>()});
    }

    http::ClientResponse fetch(const http::ClientRequest& request) {
        const auto index = requests.size();
        Json headers = Json::object();
        for (const auto& [name, value] : request.headers) headers[name] = value;
        // The lookup names its redirect mode last, the download first. Compare in one order.
        requests.push_back(
            {{"url", request.url},
             {"redirect", request.redirect == http::RedirectMode::error ? "error" : "manual"},
             {"headers", std::move(headers)}});
        const auto& answer = step->at("fetches").at(index);
        if (answer.contains("failure"))
            throw http::FetchError(http::FetchErrorKind::connect, "scripted failure");
        http::ClientResponse response;
        response.status = answer.at("status").get<int>();
        response.url = request.url;
        if (answer.contains("headers"))
            for (const auto& [name, value] : answer.at("headers").items())
                response.headers.emplace_back(name, value.get<std::string>());
        if (answer.contains("bytes")) {
            for (const auto& byte : answer.at("bytes"))
                response.body.push_back(static_cast<char>(byte.get<std::uint8_t>()));
        } else if (answer.at("body").is_string()) {
            response.body = answer.at("body").get<std::string>();
        }
        if (response.body.size() > request.max_body)
            throw http::FetchError(http::FetchErrorKind::too_large, "scripted body");
        return response;
    }
};

struct Replay {
    std::shared_ptr<web::FlowServices> services = std::make_shared<web::FlowServices>();
    Script script;

    Replay() {
        services->draft_model_id = "fixture-model";
        services->draft_cache = anatomia::cache::create_memory_store();
        services->orphan_proposal_cache = anatomia::cache::create_memory_store();
    }

    void prepare(const Json& step, bool stub) {
        script = {.step = &step};
        services->draft_llm.reset();
        if (!stub && !step.contains("stub"))
            services->draft_llm = [this](std::string_view prompt) { return script.reply(prompt); };
        services->discord.reset();
        if (step.contains("fetches"))
            services->discord.emplace(
                "fixture-token", [this](const auto& request) { return script.fetch(request); },
                200);
    }

    void check(web::App& app, const Json& step, bool stub) {
        prepare(step, stub);
        http::ServerRequest request;
        request.method = step.at("method").get<std::string>();
        request.path = step.at("path").get<std::string>();
        request.query = step.value("query", "");
        request.body = step.value("body", "");
        const auto label = request.method + " " + request.path + "?" + request.query + " " +
                           request.body.substr(0, 400);
        http::ServerResponse response;
        try {
            response = web::dispatch(web::match_route(request.method, request.path), request, &app);
        } catch (const std::exception&) {
            // create_app() answers an escaped exception like Hono does.
            response = http::ServerResponse::text(500, "Internal Server Error",
                                                  "text/plain; charset=UTF-8");
        }
        auto text = mask(response.body);
        constexpr std::string_view kMissing =
            R"({"error":"ENOENT: no such file or directory, open ')";
        if (response.status == 500 && text.starts_with(kMissing)) {
            const auto root = lapilli::json::stringify(Json(web::test::Checkout::root()));
            const auto encoded_root = root.substr(1, root.size() - 2);
            const auto path = std::string_view(text).substr(kMissing.size());
            if (path.starts_with(encoded_root + "/") || path.starts_with(encoded_root + R"(\\)"))
                text.replace(kMissing.size(), encoded_root.size(), "<CASE>");
        }
        const auto expected = step.at("text").get<std::string>();
        if (text != expected || response.status != step.at("status").get<int>())
            throw lapilli::test::Failure(
                label + "\nNative: " + std::to_string(response.status) + " " + text +
                "\nNode:   " + std::to_string(step.at("status").get<int>()) + " " + expected);
        LAPILLI_CHECK_EQ(http::header_value(response.headers, "content-type").value_or(""),
                         step.at("type").get<std::string>());
        LAPILLI_CHECK_EQ(lapilli::json::stringify(script.prompts),
                         lapilli::json::stringify(step.at("prompts")));
        LAPILLI_CHECK_EQ(lapilli::json::stringify(script.requests),
                         lapilli::json::stringify(step.at("requests")));
    }
};

// Every file left by the approvals, including the gate record and the registry.
void check_files(const Json& written) {
    std::size_t count = 0;
    for (const auto* folder : {"repo/spec", "repo/own", "repo/.anatomia"})
        if (disk::exists(folder)) count += lapilli::fs::list_files_recursive(folder).size();
    LAPILLI_CHECK_EQ(count + 1, written.size());
    for (const auto& [name, text] : written.items()) {
        const auto actual =
            mask(lapilli::fs::read_file_or_throw(lapilli::fs::from_utf8(name), 1U << 20));
        if (actual != text.get<std::string>())
            throw lapilli::test::Failure(name + "\nNative: " + actual +
                                         "\nNode:   " + text.get<std::string>());
    }
}

void replay(const std::string& name) {
    const auto& scenario = golden().at(name);
    const web::test::Checkout checkout;
    checkout.write_all(".", scenario.at("inputs"));
    anatomia::project::ProjectManagerOptions options;
    options.home_dir = "home";
    auto manager = anatomia::project::ProjectManager::load(std::move(options));
    LAPILLI_CHECK(manager);
    const bool single = name == "single";
    web::App app(single ? web::ContextSource(std::make_shared<anatomia::core::AnalysisContext>())
                        : web::ContextSource(*manager));
    Replay player;
    app.state<web::FlowState>().services = player.services;
    std::size_t requests = 0;
    for (const auto& step : scenario.at("steps")) {
        if (step.contains("write")) {
            checkout.write(step.at("write").get<std::string>(), step.at("text").get<std::string>());
        } else if (step.contains("remove")) {
            disk::remove_all(step.at("remove").get<std::string>());
        } else {
            player.check(app, step, single);
            ++requests;
        }
    }
    check_files(scenario.at("written"));
    std::cout << "  " << name << ": " << requests << " requests\n";
}
} // namespace

constexpr auto kDrafts = "read-only drafts from a project, a repository, one file and a model";
LAPILLI_TEST(kDrafts) {
    replay("drafts");
    replay("model");
    replay("broken");
    replay("single");
}

constexpr auto kApproval = "Gate A input checks, conflicts, overrides and written files";
LAPILLI_TEST(kApproval) {
    replay("approval");
    replay("changedSpec");
    replay("registered");
}

constexpr auto kOrphans = "orphan investigation, model proposals and Gate B approval";
LAPILLI_TEST(kOrphans) { replay("orphans"); }

constexpr auto kDiscord = "Discord lookup, attachment choice, redirects and size limits";
LAPILLI_TEST(kDiscord) { replay("discord"); }
