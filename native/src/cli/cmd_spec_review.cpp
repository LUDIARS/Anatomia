// @spec AIFormat 準拠 spec 構造レビュー
#include "obs/request_usage.hpp"
#include "obs/vestigium.hpp"
#include "registry.hpp"
#include "spec_review/format.hpp"
#include "spec_review/report.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/js_math.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <array>
#include <filesystem>

namespace anatomia::cli {
namespace {
struct ReviewArgs {
    std::string repo;
    std::optional<std::string> project;
    bool json = false;
};
// The shared Node parser consumes these values even for a spec-only review.
bool consumes_value(std::string_view token) {
    constexpr std::array<std::string_view, 12> kFlags{
        "--diff",  "-d",       "--file", "-f",         "--task",           "-t",
        "--limit", "--output", "-o",     "--baseline", "--write-baseline", "--base"};
    return std::ranges::find(kFlags, token) != kFlags.end();
}
bool positive_depth(std::string_view text) {
    const auto value = lapilli::text::js_trim_start(text);
    const auto offset = value.starts_with('+') ? 1U : 0U;
    const auto end = value.find_first_not_of("0123456789", offset);
    const auto digits =
        std::string_view(value).substr(offset, end == std::string::npos ? end : end - offset);
    const auto number = lapilli::js_math::js_to_number(digits);
    return lapilli::js_math::js_is_integer(number) && number >= 1;
}
// parseArgs validates these shared flags before dispatching a review.
std::optional<Error> validate_option(std::string_view token, std::string_view value) {
    if (token == "--max-depth" && !positive_depth(value))
        return Error{.message = "anatomia: --max-depth expects a positive integer"};
    if (token == "--mode" && value != "exact" && value != "prefix" && value != "substring")
        return Error{.message = "anatomia: Invalid --mode \"" + std::string(value) +
                                "\". Expected: exact | prefix | substring"};
    return {};
}
bool plan_value(Arguments args, std::size_t i) {
    return args[i] == "--plan" && i + 1 < args.size() && !args[i + 1].starts_with('-');
}
std::string_view next_value(Arguments args, std::size_t& index) {
    ++index;
    return index < args.size() ? args[index] : std::string_view{};
}
// Parse a single option, consuming any associated value.
std::optional<Error> apply_option(ReviewArgs& options, Arguments args, std::size_t& index) {
    const auto token = args[index];
    if (token == "--repo" || token == "-r") {
        if (++index < args.size()) options.repo = args[index];
    } else if (token == "-j" || token == "--json")
        options.json = true;
    else if (token == "--project" || token == "-p") {
        options.project.reset();
        if (++index < args.size()) options.project = args[index];
    } else if (token == "--mode" || token == "--max-depth") {
        return validate_option(token, next_value(args, index));
    } else if (consumes_value(token) || plan_value(args, index))
        ++index;
    return {};
}
Expected<ReviewArgs, Error> parse_review(Arguments args) {
    ReviewArgs options;
    options.repo = lapilli::fs::to_utf8(std::filesystem::current_path());
    for (std::size_t i = 0; i < args.size(); ++i) {
        const auto error = apply_option(options, args, i);
        if (error) return Unexpected(*error);
    }
    return options;
}
Result run_review(const ReviewArgs& options) {
    const auto report = spec_review::review_spec(options.repo);
    if (!report) return Unexpected(Error{.message = report.error().message});
    if (options.json)
        return Output{.output = lapilli::json::stringify(spec_review::report_json(*report), 2)};
    return Output{.output = spec_review::format_spec_review(*report)};
}
} // namespace
Result cmd_spec_review(Arguments args) {
    const auto options = parse_review(args);
    if (!options) return Unexpected(options.error());
    obs::init_vestigium({.capture_console = false});
    obs::install_crash_logging();
    Json context{{"subcommand", "spec-review"},
                 {"project", options->project ? Json(*options->project) : Json(nullptr)},
                 {"project_action", nullptr},
                 {"repo", options->repo}};
    obs::vg_write("info", "anatomia cli start", context);
    auto result = obs::observe_request(
        "cli", "spec-review",
        [&] {
            return obs::with_vg_span("cli.spec-review", context,
                                     [&] { return run_review(*options); });
        },
        obs::caller_from_env(),
        [](const Result& output) { return output && output->exit_code == 0 ? 200 : 500; });
    const auto status = result ? result->exit_code : result.error().exit_code;
    context["exit_code"] = status;
    obs::vg_write(status == 0 ? "info" : "warn", "anatomia cli exit", context);
    obs::vg_shutdown();
    return result;
}
} // namespace anatomia::cli
