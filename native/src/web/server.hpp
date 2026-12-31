#pragma once

#include "common/expected.hpp"
#include "idle.hpp"
#include "request_usage.hpp"

#include <lapilli/http/server.hpp>

#include <cstdint>
#include <functional>
#include <optional>
#include <string>

namespace anatomia::web {

class App;

// Configuration and synchronous callbacks for a single HTTP listener.
struct WebServerOptions {
    std::string hostname = "127.0.0.1";
    std::uint16_t port = 4200;
    std::optional<std::string> home_dir;
    std::string token;
    double idle_ms = kDefaultIdleMs;
    RequestRecorder record;
    std::function<void(std::uint16_t)> on_listening;
    // Runs after the port is held and before the first request. A message keeps the server down.
    std::function<std::optional<std::string>()> before_run;
    // Whether anything but this listener was in use since the last call. Delays the idle stop.
    std::function<bool()> used_elsewhere;
    // Borrowed until start_server returns.
    App* app = nullptr;
};

enum class WebServerStartStatus : std::uint8_t { Stopped, Idle, AddressInUse };

// Thread-safety: one I/O thread per app. Callbacks are synchronous and non-reentrant.
[[nodiscard]] lapilli::http::SyncHandler create_app(std::string token,
                                                    RequestRecorder record = nullptr,
                                                    std::function<void()> on_access = nullptr,
                                                    App* app = nullptr);
// Blocks until the server stops. on_listening receives the actual port, including ephemeral binds.
[[nodiscard]] Expected<WebServerStartStatus, std::string> start_server(
    const WebServerOptions& options);

} // namespace anatomia::web
