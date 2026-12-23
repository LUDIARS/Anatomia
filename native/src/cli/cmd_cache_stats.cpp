#include "cache/cost_estimate.hpp"
#include "obs/request_usage.hpp"
#include "obs/vestigium.hpp"
#include "registry.hpp"

#include <lapilli/fs.hpp>

#include <filesystem>
#include <optional>
#include <string>

namespace anatomia::cli {
namespace {
// Parse only cache-stats options and preserve the last --log value.
Output cache_stats(Arguments args) {
    bool json = false;
    std::optional<std::string_view> log;
    for (std::size_t i = 0; i < args.size(); ++i) {
        if (args[i] == "--json" || args[i] == "-j")
            json = true;
        else if (args[i] == "--log" || args[i] == "-l") {
            log.reset();
            if (++i < args.size()) log = args[i];
        }
    }
    const auto env = lapilli::process::current_environment();
    const auto path =
        log ? std::string(*log) : lapilli::process::env_get(env, "ANATOMIA_CACHE_LOG").value_or("");
    if (path.empty()) {
        return {.output =
                    "no transcript: set ANATOMIA_CACHE_LOG (and run verify/analyze via MCP) or "
                    "pass --log <path.jsonl>",
                .exit_code = 1};
    }
    const auto report = cache::aggregate(cache::read_events(path));
    const auto params = cache::resolve_cost_params(env);
    const auto cost = cache::estimate_cost(report, {}, params);
    if (json) {
        auto value = cache::report_json(report);
        value["cost"] = cache::cost_json(cost);
        return {.output = lapilli::json::stringify(value, 2)};
    }
    auto text = cache::format_report(report);
    if (cost) text += "\n\n" + cache::format_cost(*cost, params);
    return {.output = std::move(text)};
}

struct Shutdown {
    Shutdown() = default;
    Shutdown(const Shutdown&) = delete;
    Shutdown& operator=(const Shutdown&) = delete;
    Shutdown(Shutdown&&) = delete;
    Shutdown& operator=(Shutdown&&) = delete;
    ~Shutdown() { obs::vg_shutdown(); }
};
} // namespace

Result cmd_cache_stats(Arguments args) {
    obs::init_vestigium({.capture_console = false});
    const Shutdown shutdown;
    obs::install_crash_logging();
    lapilli::Json context = {{"subcommand", "cache-stats"},
                             {"project", nullptr},
                             {"project_action", nullptr},
                             {"repo", lapilli::fs::to_utf8(std::filesystem::current_path())}};
    obs::vg_write("info", "anatomia cli start", context);
    auto result = obs::observe_request(
        "cli", "cache-stats",
        [&] {
            return obs::with_vg_span("cli.cache-stats", context, [&] { return cache_stats(args); });
        },
        obs::caller_from_env(),
        [](const Output& output) { return output.exit_code == 0 ? 200 : 500; });
    context["exit_code"] = result.exit_code;
    obs::vg_write(result.exit_code == 0 ? "info" : "warn", "anatomia cli exit", context);
    return result;
}
} // namespace anatomia::cli
