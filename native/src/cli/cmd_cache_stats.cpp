#include "cache/cost_estimate.hpp"
#include "obs/request_usage.hpp"
#include "obs/vestigium.hpp"
#include "registry.hpp"

#include <lapilli/fs.hpp>

#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <utility>

namespace anatomia::cli {
namespace {
// Parse only cache-stats options and preserve the last --log value.
Result cache_stats(Arguments args) {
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
        return Output{
            .output =
                "no transcript: set ANATOMIA_CACHE_LOG (and run verify/analyze via MCP) or "
                "pass --log <path.jsonl>",
            .exit_code = 1};
    }
    const auto events = cache::read_event_values(path);
    // Node treats a missing or unreadable file as an empty transcript.
    if (!events && events.error() != cache::CacheError::ReadError)
        return Unexpected{Error{.message = std::string(cache::to_string(events.error()))}};
    const auto rows =
        events ? std::span<const cache::CacheValue>(*events) : std::span<const cache::CacheValue>{};
    auto text =
        cache::CacheStatsReport::format_transcript(rows, cache::resolve_cost_params(env), json);
    if (!text) return Unexpected{Error{.message = std::string(cache::to_string(text.error()))}};
    return Output{.output = std::move(*text)};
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
    const auto run = [args] { return cache_stats(args); };
    auto result = obs::observe_request(
        "cli", "cache-stats", [&] { return obs::with_vg_span("cli.cache-stats", context, run); },
        obs::caller_from_env(),
        [](const Result& output) { return output && output->exit_code == 0 ? 200 : 500; });
    const auto status = result ? result->exit_code : result.error().exit_code;
    context["exit_code"] = status;
    obs::vg_write(status == 0 ? "info" : "warn", "anatomia cli exit", context);
    return result;
}
} // namespace anatomia::cli
