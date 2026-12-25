#include "web/request_usage.hpp"
#include "web/server.hpp"

#include <lapilli/crypto.hpp>
#include <lapilli/fs.hpp>
#include <lapilli/test/check.hpp>

#include <filesystem>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
namespace web = anatomia::web;
using Request = lapilli::http::ServerRequest;
using lapilli::Json;
} // namespace

constexpr auto kRequestEvents = "log templates, denial, 404 and observer exclusion agree with Hono";
LAPILLI_TEST(kRequestEvents) {
    const auto data = lapilli::json::parse(lapilli::fs::read_file_or_throw("server.json", 65536));
    auto events = std::make_shared<std::vector<Json>>();
    auto accesses = std::make_shared<int>(0);
    auto app = web::create_app(
        "fixture", [events](const Json& event) { events->push_back(event); },
        [accesses] { ++*accesses; });
    Request req;
    req.method = "GET";
    req.path = "/private-url";
    req.query = "secret=1";
    LAPILLI_CHECK_EQ(app(req).status, 404);
    req.method = "POST";
    req.path = "/api/projects";
    req.body = "private-body";
    LAPILLI_CHECK_EQ(app(req).status, 401);
    req.method = "GET";
    req.path = "/api/request-usage";
    LAPILLI_CHECK_EQ(app(req).status, 501);
    req.path = "/";
    req.headers = {{"X-Anatomia-Caller", "Panel"}};
    LAPILLI_CHECK_EQ(app(req).status, 200);
    LAPILLI_CHECK_EQ(*accesses, 3);
    LAPILLI_CHECK_EQ(events->size(), 3U);
    for (std::size_t i = 0; i < events->size(); ++i) {
        auto event = events->at(i);
        LAPILLI_CHECK(event.at("duration_ms").get<double>() >= 0);
        event.erase("duration_ms");
        LAPILLI_CHECK_EQ(event, data.at("usage").at(i));
    }
    req.path = "/api/projects/private-id/review";
    req.headers = {{"X-Anatomia-Caller", "Cc_1-test"}, {"Authorization", "Bearer secret"}};
    LAPILLI_CHECK_EQ(app(req).status, 501);
    LAPILLI_CHECK_EQ(events->size(), 4U);
    const auto& last = events->back();
    LAPILLI_CHECK_EQ(last.at("operation").get<std::string>(), "GET /api/projects/:id/review");
    LAPILLI_CHECK_EQ(last.at("caller").get<std::string>(), "cc_1-test");
    const auto text = lapilli::json::stringify(*events);
    LAPILLI_CHECK(text.find("private") == std::string::npos);
    LAPILLI_CHECK(text.find("secret") == std::string::npos);
}

constexpr auto kLoggingIsolation = "caller labels, failed handler and failed logging are isolated";
LAPILLI_TEST(kLoggingIsolation) {
    LAPILLI_CHECK_EQ(web::caller_label(std::string(48, 'A')), std::string(48, 'a'));
    LAPILLI_CHECK_EQ(web::caller_label(std::string(49, 'A')), "unknown");
    for (const auto* name : {"", "_app", "9app", "a.b", "a b", "a\n", "あ"})
        LAPILLI_CHECK_EQ(web::caller_label(name), "unknown");
    auto events = std::make_shared<std::vector<Json>>();
    auto failing = web::create_app(
        "", [events](const Json& event) { events->push_back(event); },
        [] { throw std::runtime_error("private"); });
    Request req;
    req.method = "GET";
    req.path = "/";
    LAPILLI_CHECK_EQ(failing(req).status, 500);
    LAPILLI_CHECK_EQ(events->size(), 1U);
    LAPILLI_CHECK_EQ(events->front().at("status").get<int>(), 500);
    auto no_log = web::create_app("", [](const Json&) { throw std::runtime_error("I/O"); });
    LAPILLI_CHECK_EQ(no_log(req).status, 200);
}

constexpr auto kVestigiumEnvelope =
    "real Vestigium JSONL envelope is readable from a fresh per-test directory";
LAPILLI_TEST(kVestigiumEnvelope) {
    const auto dir = std::filesystem::temp_directory_path() /
                     ("anatomia-http-" + lapilli::crypto::random_hex(12));
    LAPILLI_CHECK(std::filesystem::create_directory(dir));
    const auto app = web::create_app("", web::request_recorder(dir));
    Request req;
    req.method = "GET";
    req.path = "/api/projects/private-id/summary";
    LAPILLI_CHECK_EQ(app(req).status, 501);
    const auto files = lapilli::fs::list_files_recursive(dir);
    LAPILLI_CHECK_EQ(files.size(), 1U);
    LAPILLI_CHECK(files.front().starts_with("anatomia/"));
    LAPILLI_CHECK(files.front().ends_with(".jsonl"));
    const auto bytes = lapilli::fs::read_file_or_throw(dir / files.front(), 2048);
    LAPILLI_CHECK(bytes.ends_with('\n'));
    LAPILLI_CHECK(bytes.find("private-id") == std::string::npos);
    const auto row = lapilli::json::parse(bytes);
    LAPILLI_CHECK_EQ(row.at("msg").get<std::string>(), "anatomia request completed");
    LAPILLI_CHECK_EQ(row.at("ctx").at("operation").get<std::string>(),
                     "GET /api/projects/:id/summary");
    LAPILLI_CHECK_EQ(row.at("ctx").size(), 5U);
    LAPILLI_CHECK(std::filesystem::remove(dir / files.front()));
    LAPILLI_CHECK(std::filesystem::remove(dir / "anatomia"));
    LAPILLI_CHECK(std::filesystem::remove(dir));
}
