#include "obs/support.hpp"
#include "web/routes.hpp"
#include "web/server.hpp"

#include <lapilli/crypto.hpp>
#include <lapilli/fs.hpp>
#include <lapilli/test/check.hpp>

#include <cstddef>
#include <string>
#include <string_view>

namespace {
namespace web = anatomia::web;
using Request = lapilli::http::ServerRequest;

lapilli::Json golden() {
    return lapilli::json::parse(lapilli::fs::read_file_or_throw("server.json", 65536));
}

std::string example(std::string_view path) {
    std::string result;
    while (!path.empty()) {
        const auto end = path.find('/');
        const auto part = path.substr(0, end);
        result.append(part.starts_with(':') ? "fixture" : part);
        if (end == std::string_view::npos) break;
        path.remove_prefix(end + 1);
        result.push_back('/');
    }
    return result;
}
} // namespace

constexpr auto kRouteTable =
    "all mounted Hono methods and paths select the same template in mount order";
LAPILLI_TEST(kRouteTable) {
    const auto expected = golden().at("routes");
    const auto table = web::routes();
    LAPILLI_CHECK_EQ(expected.size(), 94U);
    LAPILLI_CHECK_EQ(table.size(), expected.size());
    const auto app = web::create_app("fixture");
    std::size_t served = 0;
    std::size_t deferred = 0;
    for (std::size_t i = 0; i < table.size(); ++i) {
        const auto route = table[i];
        LAPILLI_CHECK_EQ(route.method, expected.at(i).at(0).get<std::string>());
        LAPILLI_CHECK_EQ(route.path, expected.at(i).at(1).get<std::string>());
        Request req;
        req.method = route.method;
        req.path = example(route.path);
        req.remote_address = "127.0.0.1";
        req.headers = {{"Host", "localhost"}, {"Authorization", "Bearer fixture"}};
        req.body = "{}";
        LAPILLI_CHECK_EQ(web::match_route(req.method, req.path).path, route.path);
        const auto res = app(req);
        if (route.path == "/" || route.path.ends_with(".js")) {
            LAPILLI_CHECK_EQ(res.status, 200);
            ++served;
        } else if (route.path == "/api/health") {
            LAPILLI_CHECK_EQ(res.status, 200);
        } else {
            LAPILLI_CHECK_EQ(res.status, 501);
            ++deferred;
        }
    }
    LAPILLI_CHECK_EQ(served, 6U);
    LAPILLI_CHECK_EQ(deferred, 87U);
}

constexpr auto kNodeResponses =
    "HTTP status, content type, static bytes and refusal JSON match Node";
LAPILLI_TEST(kNodeResponses) {
    const auto data = golden();
    const auto app = web::create_app("fixture");
    LAPILLI_CHECK_EQ(data.at("cases").size(), 30U);
    for (const auto& sample : data.at("cases")) {
        Request req;
        req.target = sample.at("path").get<std::string>();
        req.path = req.target.substr(0, req.target.find('?'));
        req.remote_address = sample.at("remote").get<std::string>();
        req.method = sample.at("method").get<std::string>();
        req.body = sample.value("body", "");
        for (const auto& [key, value] : sample.at("headers").items()) {
            req.headers.emplace_back(key, value.get<std::string>());
        }
        const auto res = app(req);
        LAPILLI_CHECK_EQ(res.status, sample.at("status").get<int>());
        LAPILLI_CHECK_EQ(lapilli::http::header_value(res.headers, "content-type").value_or(""),
                         sample.at("type").get<std::string>());
        if (sample.contains("text")) {
            LAPILLI_CHECK_EQ(res.body, sample.at("text").get<std::string>());
        } else {
            LAPILLI_CHECK_EQ(lapilli::crypto::sha256_hex(res.body),
                             sample.at("sha256").get<std::string>());
        }
    }
}

constexpr auto kHealth =
    "liveness answers like Node, without a token, a usage record or an access timestamp";
LAPILLI_TEST(kHealth) {
    const auto cases =
        lapilli::json::parse(lapilli::fs::read_file_or_throw("../04/main-sync.json", 1U << 20))
            .at("health");
    LAPILLI_CHECK_EQ(cases.size(), 25U);
    for (const auto& sample : cases) {
        const auto& version = sample.at("version");
        anatomia::obs::test::set_env("EXCUBITOR_SERVICE_VERSION",
                                     version.is_null() ? "" : version.get<std::string>());
        std::size_t recorded = 0;
        std::size_t accessed = 0;
        const auto app = web::create_app(
            "fixture", [&recorded](const auto&) { ++recorded; }, [&accessed] { ++accessed; });
        anatomia::obs::test::set_env("EXCUBITOR_SERVICE_VERSION", "later");
        Request req;
        req.target = sample.at("path").get<std::string>();
        req.path = req.target.substr(0, req.target.find('?'));
        req.method = sample.at("method").get<std::string>();
        const auto res = app(req);
        const auto status = sample.at("status").get<int>();
        LAPILLI_CHECK_EQ(res.status, status);
        LAPILLI_CHECK_EQ(lapilli::http::header_value(res.headers, "content-type").value_or(""),
                         sample.at("type").get<std::string>());
        // The listener drops the body of a HEAD response.
        if (req.method != "HEAD") LAPILLI_CHECK_EQ(res.body, sample.at("body").get<std::string>());
        const std::size_t observed = status == 200 ? 0 : 1;
        LAPILLI_CHECK_EQ(recorded, observed);
        LAPILLI_CHECK_EQ(accessed, observed);
    }
}

constexpr auto kRouteBoundaries =
    "no wildcard file serving, no empty parameters or method substitution";
LAPILLI_TEST(kRouteBoundaries) {
    const auto app = web::create_app("");
    Request req;
    req.method = "GET";
    for (const auto* path :
         {"/public/index.html", "/../auth.ts", "/domain-view-logic.d.ts", "/api/projects//summary",
          "/api/projects/p/missing", "//", "/api%2Fprojects", "/source-view-panel.js/extra",
          "/%252e%252e/auth.ts"}) {
        req.path = path;
        LAPILLI_CHECK_EQ(app(req).status, 404);
    }
    req.method = "POST";
    req.path = "/";
    LAPILLI_CHECK_EQ(app(req).status, 404);
    req.path = "/api/projects/p/source-view/launch";
    req.body = "{}";
    LAPILLI_CHECK_EQ(app(req).status, 403);
}
