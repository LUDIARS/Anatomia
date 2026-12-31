#include "registry.hpp"
#include "obs/vestigium.hpp"
#include "project/manager.hpp"
#include "web/routes/app.hpp"
#include "web/server.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/js_math.hpp>
#include <lapilli/json.hpp>
#include <lapilli/process.hpp>
#include <lapilli/text.hpp>

#include <lorica/checked_integer.hpp>

#include <charconv>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>
#include <utility>

namespace anatomia::cli {
namespace {
// parseWebArgs uses parseInt(raw, 10): accept a sign and stop at the first non-digit.
Expected<std::uint16_t, Error> parse_port(std::string_view raw) {
    const auto trimmed = lapilli::text::js_trim_start(raw);
    auto digits = std::string_view(trimmed);
    if (digits.starts_with('+') || digits.starts_with('-')) digits.remove_prefix(1);
    const auto prefix = digits.substr(0, digits.find_first_not_of("0123456789"));
    int port = 0;
    if (!prefix.empty() &&
        std::from_chars(prefix.data(), prefix.data() + prefix.size(), port).ec == std::errc{}) {
        if (trimmed.starts_with('-')) port = -port;
        if (auto value = lorica::narrow<std::uint16_t>(port)) return *value;
    }
    const auto number = prefix.empty()
                            ? "NaN"
                            : lapilli::json::number_to_js_string(lapilli::js_math::js_to_number(
                                  (trimmed.starts_with('-') ? "-" : "") + std::string(prefix)));
    return Unexpected(
        Error{.message = "[anatomia-crash] uncaughtException RangeError [ERR_SOCKET_BAD_PORT]: "
                         "options.port should be >= 0 and < 65536. Received type number (" +
                         number + ")."});
}

Expected<web::WebServerOptions, Error> parse_web_args(Arguments args) {
    web::WebServerOptions options;
    std::string_view port = "4200";
    while (!args.empty()) {
        const auto flag = args.front();
        args = args.subspan(1);
        if (flag != "--port" && flag != "--home") continue;
        if (flag == "--port")
            port = args.empty() ? "4200" : args.front();
        else if (!args.empty())
            options.home_dir = args.front();
        else
            options.home_dir.reset();
        if (!args.empty()) args = args.subspan(1);
    }
    auto parsed = parse_port(port);
    if (!parsed) return Unexpected(parsed.error());
    options.port = *parsed;
    return options;
}

void configure_from_environment(web::WebServerOptions& options) {
    const auto env = lapilli::process::current_environment();
    const auto get = [&env](std::string_view name) {
        return lapilli::process::env_get(env, name).value_or("");
    };
    options.token = get("ANATOMIA_WEB_TOKEN");
    options.idle_ms = web::resolve_idle_ms(get("ANATOMIA_IDLE_SHUTDOWN_MS"));
    if (get("ANATOMIA_VESTIGIUM") != "0" && get("NODE_ENV") != "test" && get("VITEST") != "true") {
        const auto dir = get("VESTIGIUM_LOGS_DIR");
        options.record = web::request_recorder(
            lapilli::fs::from_utf8(lapilli::text::js_trim(dir).empty() ? "logs" : dir));
    }
}
} // namespace

Result cmd_web(Arguments args) {
    auto parsed = parse_web_args(args);
    if (!parsed) return Unexpected(parsed.error());
    auto& options = *parsed;
    configure_from_environment(options);
    const auto endpoint = options.hostname + ":" + std::to_string(options.port);
    const auto minutes =
        lapilli::json::number_to_js_string(lapilli::js_math::js_round(options.idle_ms / 60000));
    options.on_listening = [endpoint, minutes, idle = options.idle_ms](std::uint16_t) {
        std::cout << "[anatomia/web] listening on http://" << endpoint << '\n';
        if (idle > 0)
            std::cout << "[anatomia/web] idle shutdown after " << minutes << "min of no access\n";
        std::cout.flush();
    };
    project::ProjectManagerOptions project_options;
    project_options.home_dir = options.home_dir;
    auto manager = project::ProjectManager::load(std::move(project_options));
    if (!manager) return Unexpected(Error{.message = manager.error().message});
    web::App app{web::ContextSource{*manager}};
    options.app = &app;
    // A model can take minutes. Its answer has no reader any more.
    options.on_abandon = [] {
        obs::vg_shutdown();
        std::cout.flush();
        std::_Exit(0);
    };
    const auto result = web::start_server(options);
    if (!result) return Unexpected(Error{.message = result.error()});
    if (*result == web::WebServerStartStatus::AddressInUse) {
        return Unexpected(Error{
            .message = "[anatomia/web] " + endpoint + " is already in use; duplicate start skipped",
            .exit_code = 0});
    }
    if (*result == web::WebServerStartStatus::Idle)
        return Output{.output = "[anatomia/web] idle for " + minutes + "min — shutting down"};
    return Output{};
}

} // namespace anatomia::cli
