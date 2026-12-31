#include "checkout.hpp"
#include "contracts/runtime.hpp"
#include "core/analyze.hpp"
#include "web/routes.hpp"
#include "web/routes/app.hpp"
#include "web/source_view_content.hpp"
#include "web/source_view_launch.hpp"
#include "web/source_view_target.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/json.hpp>
#include <lapilli/test/check.hpp>
#include <lapilli/text.hpp>

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace {
namespace web = anatomia::web;
namespace disk = std::filesystem;
using lapilli::Json;
using web::test::Checkout;

lapilli::process::EnvList environment(const Json& call) {
    lapilli::process::EnvList env;
    if (call.contains("env"))
        for (const auto& [name, value] : call.at("env").items())
            env.emplace_back(name, value.get<std::string>());
    return env;
}

// Repeat what the recorder does to the files between the analysis and the first request.
void apply(const Json& changes) {
    for (const auto& change : changes) {
        const auto kind = change.at(0).get<std::string>();
        const auto path =
            disk::path("repo") / lapilli::fs::from_utf8(change.at(1).get<std::string>());
        if (kind == "write") lapilli::fs::write_file(path, change.at(2).get<std::string>());
        if (kind == "fill")
            lapilli::fs::write_file(path, std::string(change.at(2).get<std::size_t>(), 'a'));
        if (kind == "bytes") {
            std::string bytes;
            for (const auto& byte : change.at(2))
                bytes.push_back(static_cast<char>(byte.get<std::uint8_t>()));
            lapilli::fs::write_file(path, bytes);
        }
        if (kind == "remove") LAPILLI_CHECK(disk::remove(path));
        if (kind == "directory") LAPILLI_CHECK(disk::create_directory(path));
        if (kind == "link") disk::create_symlink(change.at(2).get<std::string>(), path);
    }
}

lapilli::http::ServerRequest request(const Json& call) {
    lapilli::http::ServerRequest http;
    http.method = call.at("method").get<std::string>();
    http.path = call.at("path").get<std::string>();
    http.query = call.at("query").get<std::string>();
    http.target = http.path + "?" + http.query;
    http.body = call.value("body", "");
    http.remote_address = call.value("remote", "127.0.0.1");
    if (call.contains("headers"))
        for (const auto& [name, value] : call.at("headers").items())
            http.headers.emplace_back(name, value.get<std::string>());
    return http;
}

struct Replay {
    std::shared_ptr<web::SourceViewerHost> host = std::make_shared<web::SourceViewerHost>();
    Json starts = Json::array();

    // Answer one recorded call, starting a process only where the recorder did.
    void check(web::App& app, const Json& call) {
        starts = Json::array();
        host->environment = [&] { return environment(call); };
        host->start =
            call.contains("real")
                ? web::SourceViewerHost::start_detached()
                : [this](const std::vector<std::string>& argv) {
                      for (const auto& word : argv) LAPILLI_CHECK(!word.contains('\0'));
                      Json words = Json::array();
                      for (const auto& word : argv)
                          words.push_back(web::test::replace_all(word, Checkout::root(), "<CASE>"));
                      starts.push_back(std::move(words));
                      return std::optional<std::string>{};
                  };
        app.install(host);
        const auto http = request(call);
        lapilli::http::ServerResponse response;
        try {
            response = web::dispatch(web::match_route(http.method, http.path), http, &app);
        } catch (const std::exception& error) {
            throw lapilli::test::Failure(http.target + " " + http.body + ": " + error.what());
        }
        if (response.body != call.at("text").get<std::string>())
            throw lapilli::test::Failure(http.target + " " + http.body +
                                         "\nNative: " + response.body +
                                         "\nNode:   " + call.at("text").get<std::string>());
        LAPILLI_CHECK_EQ(response.status, call.at("status").get<int>());
        LAPILLI_CHECK_EQ(lapilli::http::header_value(response.headers, "content-type").value_or(""),
                         call.at("type").get<std::string>());
        LAPILLI_CHECK_EQ(lapilli::json::stringify(starts),
                         lapilli::json::stringify(call.at("starts")));
    }
};
} // namespace

constexpr auto kRequests =
    "candidates, windows, refusals, viewer settings and launch arguments match Node";
LAPILLI_TEST(kRequests) {
    const auto golden =
        lapilli::json::parse(lapilli::fs::read_file_or_throw("source-view.json", 1U << 20));
    const Checkout checkout;
    checkout.write_all("repo", golden.at("files"));
    for (const auto* name : {"outside.txt", "viewer.bin", "mono.ttf"}) checkout.write(name, "");
    anatomia::core::AnalyzeOptions quiet;
    quiet.quiet = true;
    auto analyzed = anatomia::core::analyze("repo", quiet);
    LAPILLI_CHECK(analyzed);
    web::App single{web::ContextSource(
        std::make_shared<const anatomia::core::AnalysisContext>(std::move(*analyzed)))};
    anatomia::project::ProjectManager manager;
    web::App registry{web::ContextSource(manager)};
    apply(golden.at("changes"));

    Replay replay;
    for (const auto& call : golden.at("calls"))
        replay.check(call.contains("registry") ? registry : single, call);
    LAPILLI_CHECK_EQ(golden.at("calls").size(), 110U);
    // The observations hold verdicts only. No path, host or body reaches the log.
    const auto log = lapilli::fs::read_file_or_throw("logs/contracts.jsonl", 1U << 20);
    LAPILLI_CHECK(log.contains("\"contract\":\"C-1\"") && log.contains("\"contract\":\"C-2\""));
    LAPILLI_CHECK(!log.contains("violated") && !log.contains("shared.ts"));
}

constexpr auto kLines = "line breaks count and split like Tela's reader";
LAPILLI_TEST(kLines) {
    const auto golden =
        lapilli::json::parse(lapilli::fs::read_file_or_throw("source-view.json", 1U << 20));
    for (const auto& row : golden.at("text")) {
        const auto text = row.at("value").get<std::string>();
        LAPILLI_CHECK_EQ(web::count_source_lines(text), row.at("count").get<std::size_t>());
        LAPILLI_CHECK(Json(web::split_source_lines(text)) == row.at("lines"));
    }
}

#ifndef _WIN32
constexpr auto kDetached =
    "a started viewer has its own session, no shell and no server descriptor";
LAPILLI_TEST(kDetached) {
    using namespace std::chrono_literals;
    const Checkout checkout;
    checkout.write("view er.sh",
                   "#!/bin/sh\nprintf '%s|' \"$@\" > seen.part\n"
                   "ls -l /proc/$$/fd | grep -c secret.txt >> seen.part\n"
                   "cut -d' ' -f6 /proc/$$/stat >> seen.part\necho $$ >> seen.part\n"
                   "mv seen.part seen\n");
    checkout.write("secret.txt", "");
    disk::permissions("view er.sh", disk::perms::owner_all);
    // Deliberately inheritable, like a socket which was opened without close-on-exec.
    const std::unique_ptr<std::FILE, int (*)(std::FILE*)> held(std::fopen("secret.txt", "r"),
                                                               std::fclose);
    LAPILLI_CHECK(held != nullptr);
    const web::SourceTarget target{
        .absolute_path = "/a b/$(touch no)/画面.ts", .file = "画面.ts", .line = 3, .line_count = 3};
    const auto start = web::SourceViewerHost::start_detached();
    LAPILLI_CHECK(web::launch_source_viewer({.bin = "./view er.sh", .font = "font", .font_size = 9},
                                            target, start));
    for (int i = 0; i < 200 && !disk::exists("seen"); ++i) std::this_thread::sleep_for(20ms);
    const auto seen = lapilli::fs::read_file_or_throw("seen", 4096);
    const auto end = seen.rfind('|');
    LAPILLI_CHECK_EQ(seen.substr(0, end + 1),
                     "--font|font|--font-size|9|--source|/a b/$(touch no)/画面.ts|--line|3|");
    const auto facts = lapilli::text::split(seen.substr(end + 1), '\n');
    LAPILLI_CHECK_EQ(facts.at(0), "0");
    LAPILLI_CHECK_EQ(facts.at(1), facts.at(2));
    LAPILLI_CHECK(!disk::exists("no"));
}
#endif
