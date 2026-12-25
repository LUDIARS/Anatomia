#include "web/auth.hpp"
#include "web/server.hpp"
#include "web/source_view_request.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/json.hpp>
#include <lapilli/test/check.hpp>

#include <string>

namespace {
namespace web = anatomia::web;
using Request = lapilli::http::ServerRequest;
using Origin = web::LaunchOrigin;
} // namespace

constexpr auto kLoopbackBinding =
    "blank token, loopback spellings and non-loopback startup failure";
LAPILLI_TEST(kLoopbackBinding) {
    LAPILLI_CHECK(web::resolve_web_token("").empty());
    LAPILLI_CHECK(web::resolve_web_token(" \t　").empty());
    LAPILLI_CHECK_EQ(web::resolve_web_token("　fixture \r\n"), "fixture");
    for (const auto* name :
         {"127.0.0.1", "127.1.2.3", "LOCALHOST", "localhost", "::1", "[::1]", "::ffff:127.0.0.1"}) {
        LAPILLI_CHECK(web::is_loopback_host(name));
        LAPILLI_CHECK(web::bind_address(name, "").has_value());
    }
    for (const auto* name : {"0.0.0.0", "::", "192.0.2.3", "example.com"}) {
        LAPILLI_CHECK(!web::is_loopback_host(name));
        LAPILLI_CHECK(!web::bind_address(name, "  "));
        LAPILLI_CHECK(web::bind_address(name, "fixture").has_value());
    }
    web::WebServerOptions options;
    options.hostname = "0.0.0.0";
    options.port = 0;
    options.idle_ms = 10;
    const auto result = web::start_server(options);
    LAPILLI_CHECK(!result);
    const auto golden = lapilli::json::parse(lapilli::fs::read_file_or_throw("server.json", 65536));
    LAPILLI_CHECK_EQ(result.error(), golden.at("bindError").get<std::string>());
}

constexpr auto kMutationAuthorization =
    "mutation middleware runs before route selection and compares complete bearer credentials";
LAPILLI_TEST(kMutationAuthorization) {
    auto gated = web::create_app(" fixture ");
    auto open = web::create_app(" ");
    Request req;
    req.path = "/api/projects";
    for (const auto* method : {"POST", "PUT", "PATCH", "DELETE"}) {
        req.method = method;
        for (const auto* wrong : {"Basic fixture", "Bearer", "Bearerfixture", "Bearer x",
                                  "Bearer fixture-more", "Bearer fixtUre"}) {
            req.headers = {{"Authorization", wrong}};
            LAPILLI_CHECK_EQ(gated(req).status, 401);
        }
        req.headers = {{"AUTHORIZATION", "  bEaReR\t fixture "}};
        LAPILLI_CHECK(web::mutation_authorized(req, "fixture"));
        req.headers.emplace_back("Authorization", "Bearer other");
        LAPILLI_CHECK_EQ(gated(req).status, 401);
    }
    req.method = "POST";
    req.headers.clear();
    LAPILLI_CHECK_EQ(open(req).status, 501);
    req.headers = {{"Authorization", "Bearer fixture"}};
    LAPILLI_CHECK_EQ(gated(req).status, 501);
    req.path = "/api/projects/p";
    req.method = "DELETE";
    LAPILLI_CHECK_EQ(gated(req).status, 501);
    req.headers.clear();
    for (const auto* method : {"GET", "HEAD", "OPTIONS"}) {
        req.method = method;
        LAPILLI_CHECK(web::mutation_authorized(req, "fixture"));
    }
}

constexpr auto kLaunchOrigin =
    "direct loopback source launches require an HTTP authority and matching origin";
LAPILLI_TEST(kLaunchOrigin) {
    Request req;
    req.remote_address = "::ffff:127.0.0.1";
    for (const std::string host :
         {"[::1]", "[::1]:4200", "localhost", "localhost:4200", "127.0.0.1"}) {
        req.headers = {{"Host", host}, {"Origin", "http://" + host}};
        LAPILLI_CHECK_EQ(web::classify_launch_request(req), Origin::Local);
    }
    for (const std::string host :
         {"", "example.com", "127.example.com", "localhost.evil.example", "localhost@evil.example",
          "localhost/path", "::1", "[::1]:", "localhost:65536", "localhost?query"}) {
        req.headers = {{"Host", host}, {"Origin", "http://" + host}};
        LAPILLI_CHECK_EQ(web::classify_launch_request(req), Origin::CrossOrigin);
        req.headers.pop_back();
        LAPILLI_CHECK_EQ(web::classify_launch_request(req), Origin::CrossOrigin);
    }
    req.headers = {{"host", "localhost"}, {"X-Forwarded-For", " "}, {"x-forwarded-for", "proxy"}};
    LAPILLI_CHECK_EQ(web::classify_launch_request(req), Origin::Forwarded);
    req.remote_address = "192.0.2.7";
    LAPILLI_CHECK_EQ(web::classify_launch_request(req), Origin::RemoteClient);
    req.remote_address = "127.0.0.1";
    req.headers = {{"host", "localhost"}, {"host", "example.com"}};
    LAPILLI_CHECK_EQ(web::classify_launch_request(req), Origin::CrossOrigin);
    req.headers = {{"host", "localhost"}, {"Origin", "http://localhost"}, {"origin", "null"}};
    LAPILLI_CHECK_EQ(web::classify_launch_request(req), Origin::CrossOrigin);
}
