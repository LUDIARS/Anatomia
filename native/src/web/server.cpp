#include "server.hpp"

#include "auth.hpp"
#include "common/environment.hpp"
#include "routes.hpp"
#include "workers.hpp"

#include <lapilli/json.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <exception>
#include <memory>
#include <mutex>
#include <stop_token>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>

namespace anatomia::web {
namespace {
using Clock = std::chrono::steady_clock;
using Milliseconds = std::chrono::duration<double, std::milli>;
using Request = lapilli::http::ServerRequest;
using Response = lapilli::http::ServerResponse;

// More than a browser and a few agents open at once. Nearly all of them wait, for the gate of the
// app or for a model.
constexpr std::size_t kWorkers = 32;
constexpr std::chrono::milliseconds kGrace{500};

double now_ms() noexcept { return Milliseconds(Clock::now().time_since_epoch()).count(); }

bool is_report_read(bool reporting, std::string_view method) noexcept {
    return reporting && (method == "GET" || method == "HEAD");
}

Response unauthorized() {
    return Response::text(
        401,
        R"({"error":"unauthorized: mutation routes require Authorization: Bearer <ANATOMIA_WEB_TOKEN>"})",
        "application/json");
}

// The fixed-shape liveness response of AIFormat RULE_SRE section 2. A blank version is unknown.
std::string health_body() {
    const auto value = anatomia::read_environment_variable("EXCUBITOR_SERVICE_VERSION");
    auto version = lapilli::text::js_trim(lapilli::text::sanitize_utf8(value.value_or("")));
    if (version.empty()) version = "unknown";
    return lapilli::json::stringify(
        lapilli::Json{{"ok", true}, {"service", "anatomia"}, {"version", std::move(version)}});
}

// Every route behind /api/ can read a repository or wait for another request. Assets and the
// liveness probe answer at once.
bool may_wait(std::string_view target) {
    return target.starts_with("/api/") && request_path(target) != "/api/health";
}

lapilli::http::Handler on_workers(lapilli::http::SyncHandler app, Workers& workers) {
    // A task can outlive the server.
    const auto shared = std::make_shared<const lapilli::http::SyncHandler>(std::move(app));
    return [shared, &workers](Request&& request, lapilli::http::Responder responder) {
        if (!may_wait(request.path)) {
            responder.send((*shared)(request));
            return;
        }
        workers.submit([shared, request = std::move(request), responder = std::move(responder)] {
            responder.send((*shared)(request));
        });
    };
}

// Lapilli's pinned ServerError exposes the OS message, without an error code.
bool address_in_use(std::string_view message) {
    return message.starts_with("cannot listen on ") &&
           (message.ends_with("Address already in use") ||
            message.find("Only one usage of each socket address") != std::string_view::npos);
}

std::jthread idle_timer(const std::shared_ptr<lapilli::http::Server>& server,
                        const std::shared_ptr<std::atomic<double>>& last_access, double idle_ms,
                        const std::function<bool()>& in_use) {
    if (!(idle_ms > 0)) return {};
    return std::jthread([server, last_access, idle_ms, in_use](std::stop_token stop) noexcept {
        std::condition_variable_any wake;
        std::mutex mutex;
        std::unique_lock lock(mutex);
        const auto interval = Milliseconds(std::max(1.0, check_interval_ms(idle_ms)));
        while (!stop.stop_requested()) {
            wake.wait_for(lock, stop, interval, [] { return false; });
            if (stop.stop_requested()) break;
            if (in_use && in_use()) last_access->store(now_ms());
            const auto last = last_access->load();
            if (should_shutdown(last, now_ms(), idle_ms)) {
                server->stop();
                return;
            }
        }
    });
}
} // namespace

lapilli::http::SyncHandler create_app(std::string token, RequestRecorder record,
                                      std::function<void()> on_access, App* app) {
    return [secret = resolve_web_token(token), health = health_body(), record = std::move(record),
            on_access = std::move(on_access), app](const Request& request) {
        const auto start = Clock::now();
        const auto path = request_path(request.path);
        // Before request usage, access tracking and authentication: a liveness probe is never
        // recorded, never keeps an idle warm server alive and never needs a token.
        if (path == "/api/health" && (request.method == "GET" || request.method == "HEAD"))
            return Response::text(200, health, "application/json");
        const bool reporting = path == "/api/request-usage";
        const bool report_get = is_report_read(reporting, request.method);
        std::string_view operation = "/*";
        Response response;
        try {
            // The report GET is mounted before the activity and authentication middleware.
            if (!report_get && on_access) on_access();
            if (!mutation_authorized(request, secret)) {
                response = unauthorized();
            } else {
                const auto route = match_route(request.method, path);
                if (!route.path.empty()) operation = route.path;
                response = dispatch(route, request, app);
            }
        } catch (const std::exception&) {
            response = Response::text(500, "Internal Server Error", "text/plain; charset=UTF-8");
        }
        if (!reporting) {
            record_request(record, request.method, operation,
                           request.header("X-Anatomia-Caller").value_or(""), response.status,
                           Milliseconds(Clock::now() - start).count());
        }
        return response;
    };
}

Expected<WebServerStartStatus, std::string> start_server(const WebServerOptions& options) {
    const auto address = bind_address(options.hostname, options.token);
    if (!address) return Unexpected(address.error());
    lapilli::http::ServerOptions listener;
    listener.host = *address;
    listener.port = options.port;
    listener.limits.header_bytes = 16U << 10;
    listener.limits.body_bytes = 16U << 20;
    const auto last = std::make_shared<std::atomic<double>>(now_ms());
    auto app =
        create_app(options.token, options.record, [last] { last->store(now_ms()); }, options.app);
    try {
        Workers workers{kWorkers};
        auto server =
            std::make_shared<lapilli::http::Server>(listener, on_workers(std::move(app), workers));
        const auto port = server->listen();
        server->stop_on_signals();
        if (options.before_run) {
            if (auto problem = options.before_run()) return Unexpected(*std::move(problem));
        }
        if (options.on_listening) options.on_listening(port);
        auto timer = idle_timer(server, last, options.idle_ms, options.used_elsewhere);
        server->run();
        if (!workers.drain(kGrace) && options.on_abandon) options.on_abandon();
        return should_shutdown(last->load(), now_ms(), options.idle_ms)
                   ? WebServerStartStatus::Idle
                   : WebServerStartStatus::Stopped;
    } catch (const lapilli::http::ServerError& error) {
        if (address_in_use(error.what())) return WebServerStartStatus::AddressInUse;
        return Unexpected(std::string(error.what()));
    } catch (const std::system_error& error) {
        return Unexpected(std::string(error.what()));
    }
}

} // namespace anatomia::web
