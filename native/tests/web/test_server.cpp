#include "web/server.hpp"

#include <lapilli/http/client.hpp>
#include <lapilli/process.hpp>
#include <lapilli/test/check.hpp>

#include <chrono>
#include <cstdint>
#include <future>
#include <memory>
#include <optional>
#include <string>
#include <utility>

namespace {
namespace web = anatomia::web;
using namespace std::chrono_literals;
using Status = web::WebServerStartStatus;

lapilli::process::Result command(std::string port) {
    lapilli::process::Spec spec;
    spec.argv = {"./anatomia", "web", "--home", "isolated-fixture", "--port", std::move(port)};
    spec.env = {{"ANATOMIA_IDLE_SHUTDOWN_MS", "50"}, {"ANATOMIA_VESTIGIUM", "0"}};
    spec.timeout = 10s;
    return lapilli::process::run(spec);
}
} // namespace

constexpr auto kLoopbackServer =
    "real loopback socket, mutation guard, origin guard, HEAD and idle exit";
LAPILLI_TEST(kLoopbackServer) {
    auto ready = std::make_shared<std::promise<std::uint16_t>>();
    auto port = ready->get_future();
    web::WebServerOptions opts;
    opts.port = 0;
    opts.idle_ms = 1000;
    opts.token = "fixture";
    opts.on_listening = [ready](std::uint16_t value) { ready->set_value(value); };
    auto running = std::async(std::launch::async, [opts] { return web::start_server(opts); });
    LAPILLI_CHECK_EQ(port.wait_for(5s), std::future_status::ready);
    const auto base = "http://127.0.0.1:" + std::to_string(port.get());
    lapilli::http::ClientRequest req;
    req.timeout = 3s;
    req.url = base + "/source-view-panel.js?cache=1";
    const auto js = lapilli::http::fetch(req);
    LAPILLI_CHECK_EQ(js.status, 200);
    LAPILLI_CHECK(!js.body.empty());
    req.method = "HEAD";
    const auto head = lapilli::http::fetch(req);
    LAPILLI_CHECK_EQ(head.status, 200);
    LAPILLI_CHECK(head.body.empty());
    LAPILLI_CHECK_EQ(head.header("content-length").value_or(""), std::to_string(js.body.size()));
    req.method = "POST";
    req.body = "{}";
    req.url = base + "/api/projects/p/source-view/launch";
    req.headers = {{"Origin", "https://other.example"}};
    LAPILLI_CHECK_EQ(lapilli::http::fetch(req).status, 401);
    req.headers.emplace_back("Authorization", "Bearer fixture");
    const auto refusal = lapilli::http::fetch(req);
    LAPILLI_CHECK_EQ(refusal.status, 403);
    LAPILLI_CHECK_EQ(refusal.json().at("reason").get<std::string>(), "cross-origin");
    req.headers = {{"Authorization", "Bearer fixture"}, {"Origin", base}};
    LAPILLI_CHECK_EQ(lapilli::http::fetch(req).status, 501);
    LAPILLI_CHECK_EQ(running.wait_for(5s), std::future_status::ready);
    const auto result = running.get();
    LAPILLI_CHECK(result.has_value());
    LAPILLI_CHECK_EQ(*result, Status::Idle);
}

constexpr auto kAttachedParts =
    "attached parts start after the port is held, delay the idle stop and can refuse the start";
LAPILLI_TEST(kAttachedParts) {
    web::WebServerOptions opts;
    opts.port = 0;
    opts.idle_ms = 50;
    int uses = 3;
    bool listening = false;
    opts.on_listening = [&listening](std::uint16_t) { listening = true; };
    opts.used_elsewhere = [&uses] { return uses-- > 0; };
    const auto start = std::chrono::steady_clock::now();
    const auto idle = web::start_server(opts);
    LAPILLI_CHECK(idle.has_value());
    LAPILLI_CHECK_EQ(*idle, Status::Idle);
    LAPILLI_CHECK(uses < 0);
    LAPILLI_CHECK(std::chrono::steady_clock::now() - start >= 150ms);
    listening = false;
    opts.before_run = [] { return std::optional<std::string>("not today"); };
    const auto refused = web::start_server(opts);
    LAPILLI_CHECK(!refused.has_value());
    LAPILLI_CHECK_EQ(refused.error(), "not today");
    LAPILLI_CHECK(!listening);
}

constexpr auto kDuplicateStart =
    "occupied port is a controlled duplicate start, not a second listener";
LAPILLI_TEST(kDuplicateStart) {
    lapilli::http::Server listener({}, lapilli::http::synchronous(web::create_app("")));
    web::WebServerOptions opts;
    opts.port = listener.listen();
    opts.idle_ms = 50;
    auto result = web::start_server(opts);
    LAPILLI_CHECK(result.has_value());
    LAPILLI_CHECK_EQ(*result, Status::AddressInUse);
    const auto duplicate = command(std::to_string(opts.port));
    LAPILLI_CHECK(duplicate.ok());
    LAPILLI_CHECK(duplicate.out.empty());
    LAPILLI_CHECK_EQ(duplicate.err, "[anatomia/web] 127.0.0.1:" + std::to_string(opts.port) +
                                        " is already in use; duplicate start skipped\n");
}

constexpr auto kWebCommand =
    "web command parses JS decimal prefixes, validates bounds and exits at idle";
LAPILLI_TEST(kWebCommand) {
    const auto idle = command("+0ms");
    LAPILLI_CHECK(idle.ok());
    LAPILLI_CHECK(idle.err.empty());
    LAPILLI_CHECK_EQ(idle.out,
                     "[anatomia/web] listening on http://127.0.0.1:0\n"
                     "[anatomia/web] idle shutdown after 0min of no access\n"
                     "[anatomia/web] idle for 0min — shutting down\n");
    for (const auto* bad : {"-1", "65536", "invalid"}) {
        const auto result = command(bad);
        LAPILLI_CHECK_EQ(result.exit_code, 1);
        LAPILLI_CHECK(result.out.empty());
        LAPILLI_CHECK(result.err.find("ERR_SOCKET_BAD_PORT") != std::string::npos);
    }
}
