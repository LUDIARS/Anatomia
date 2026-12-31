// @spec シンボル検索と caller/callee 探索
#include "obs/request_usage.hpp"
#include "obs/vestigium.hpp"
#include "project/paths.hpp"
#include "project/query_adapters.hpp"

#include <lapilli/js_math.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace anatomia::cli {
namespace {
// Borrow argument text only during this invocation of the CLI registry.
struct SearchView {
    std::string repo;
    std::optional<std::string_view> project;
    std::string_view symbol;
    graph::SymbolLookupOptions options;
    bool json = false;
};

// parseInt(s, 10) consumes a decimal prefix. slice(0, NaN) has an end of zero.
double decimal(std::string_view raw) {
    const auto trimmed = lapilli::text::js_trim_start(raw);
    const auto sign = trimmed.starts_with('+') || trimmed.starts_with('-') ? 1U : 0U;
    const auto end = trimmed.find_first_not_of("0123456789", sign);
    if (trimmed.size() == sign || end == sign) return 0;
    return lapilli::js_math::js_to_number(std::string_view{trimmed}.substr(0, end));
}

std::ptrdiff_t slice_end(std::string_view raw) {
    const auto number = decimal(raw);
    using Bounds = std::numeric_limits<std::ptrdiff_t>;
    if (std::isnan(number)) return 0;
    if (number >= static_cast<double>(Bounds::max())) return Bounds::max();
    if (number <= static_cast<double>(Bounds::min())) return Bounds::min();
    return static_cast<std::ptrdiff_t>(number);
}

Expected<SearchView, Error> parse(Arguments args) {
    auto cwd = project::path::resolve(".");
    if (!cwd) return Unexpected{Error{std::string{node_path::to_string(cwd.error())}}};
    SearchView request;
    request.repo = std::move(*cwd);
    constexpr std::array kPaired{"--diff", "-d",       "--file", "-f",         "--task",
                                 "-t",     "--output", "-o",     "--baseline", "--write-baseline",
                                 "--base"};
    while (!args.empty()) {
        const auto flag = args.front();
        args = args.subspan(1);
        const auto take = [&]() -> std::string_view {
            if (args.empty()) return {};
            const auto next = args.front();
            args = args.subspan(1);
            return next;
        };
        if (flag == "--repo" || flag == "-r") {
            if (!args.empty()) request.repo = take();
        } else if (flag == "--project" || flag == "-p") {
            request.project.reset();
            if (!args.empty()) request.project = take();
        } else if (flag == "--json" || flag == "-j") {
            request.json = true;
        } else if (flag == "--mode") {
            const auto name = take();
            const auto mode = project::detail::match_mode(name);
            if (!mode)
                return Unexpected{Error{"anatomia: Invalid --mode \"" + std::string{name} +
                                        "\". Expected: exact | prefix | substring"}};
            request.options.mode = *mode;
        } else if (flag == "--limit") {
            request.options.limit = slice_end(take());
        } else if (flag == "--max-depth") {
            const auto count = decimal(take());
            if (!std::isfinite(count) || count < 1)
                return Unexpected{Error{"anatomia: --max-depth expects a positive integer"}};
        } else if (std::ranges::find(kPaired, flag) != kPaired.end() ||
                   (flag == "--plan" && !args.empty() && !args.front().starts_with('-'))) {
            take();
        } else if (!flag.starts_with('-') && request.symbol.empty()) {
            request.symbol = flag;
        }
    }
    return request;
}

Result render(const SearchView& request, detail::Lookup operation, std::string_view command,
              const core::AnalysisContext& context) {
    if (request.symbol.empty()) {
        const auto* message = operation == detail::Lookup::Find
                                  ? " requires a symbol name."
                                  : " requires a symbol name or anchor.";
        return Unexpected{Error{"anatomia: " + std::string{command} + message}};
    }
    const auto hits = project::detail::lookup(context, operation, request.symbol, request.options);
    if (!hits) return Unexpected{Error{std::string{graph::to_string(hits.error())}}};
    if (request.json) return detail::formatted(project::detail::hits_json(*hits));
    if (hits->empty()) return Output{"(no hits)"};
    std::string text;
    for (const auto& hit : *hits) {
        if (!text.empty()) text += '\n';
        text += hit.name + "  " + hit.file_path + ":" + std::to_string(hit.start_line) +
                "  fanIn=" + std::to_string(hit.fan_in) + " fanOut=" + std::to_string(hit.fan_out);
        if (hit.anchor) text += "  " + hit.anchor->value;
    }
    return Output{std::move(text)};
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

Result detail::formatted(const Json& value, int code, int indent) {
    try {
        return Output{lapilli::json::stringify(value, indent), code};
    } catch (const lapilli::json::JsonError& error) {
        return Unexpected{Error{error.what()}};
    }
}

Result detail::observed(std::string_view command, std::string_view action, std::string_view repo,
                        std::optional<std::string_view> project,
                        const std::function<Result()>& run) {
    obs::init_vestigium({.capture_console = false});
    const Shutdown shutdown;
    obs::install_crash_logging();
    Json context = {{"subcommand", command},
                    {"project", project ? Json(*project) : Json(nullptr)},
                    {"project_action", action.empty() ? Json(nullptr) : Json(action)},
                    {"repo", repo}};
    obs::vg_write("info", "anatomia cli start", context);
    std::string operation{command};
    if (!action.empty()) operation.append(".").append(action);
    auto result = obs::observe_request(
        "cli", operation,
        [&] { return obs::with_vg_span("cli." + std::string{command}, context, run); },
        obs::caller_from_env(), [](const Result& r) { return r && r->exit_code == 0 ? 200 : 500; });
    const auto status = result ? result->exit_code : result.error().exit_code;
    context["exit_code"] = status;
    obs::vg_write(status == 0 ? "info" : "warn", "anatomia cli exit", context);
    return result;
}

Result detail::run_symbol(Arguments args, Lookup operation, std::string_view command) {
    const auto request = parse(args);
    if (!request) return Unexpected{request.error()};
    return observed(command, {}, request->repo, request->project, [&]() -> Result {
        if (request->project && !request->project->empty()) {
            auto manager = project::ProjectManager::load();
            if (!manager) return Unexpected{Error{manager.error().message}};
            const auto ctx = manager->get_context(request->project);
            if (!ctx) return Unexpected{Error{ctx.error().message}};
            return render(*request, operation, command, **ctx);
        }
        const auto ctx = core::analyze(request->repo);
        if (!ctx) return Unexpected{Error{ctx.error().message}};
        return render(*request, operation, command, *ctx);
    });
}

Result cmd_find(Arguments args) { return detail::run_symbol(args, detail::Lookup::Find, "find"); }
} // namespace anatomia::cli
