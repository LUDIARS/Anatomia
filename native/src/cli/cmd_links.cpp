// @spec 仕様リンク
#include "core/analyze.hpp"
#include "obs/request_usage.hpp"
#include "obs/vestigium.hpp"
#include "project/fingerprint.hpp"
#include "project/manager.hpp"
#include "registry.hpp"
#include "spec/ratify.hpp"
#include "spec/stability.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/js_math.hpp>

#include <array>
#include <filesystem>
#include <map>
#include <optional>
#include <utility>
#include <vector>

namespace anatomia::cli {
namespace {
struct LinkArgsView {
    std::string_view action;
    std::string root;
    std::string project;
    std::string_view from;
    std::string_view to;
    bool json = false;
};
std::string_view value_or(Arguments args, std::size_t index, std::string_view fallback = "") {
    return index < args.size() ? args[index] : fallback;
}
// Options and the two endpoints may be interleaved.
LinkArgsView parse_links(Arguments args) {
    LinkArgsView result{};
    result.root = lapilli::fs::to_utf8(std::filesystem::current_path());
    if (!args.empty()) result.action = args.front();
    std::vector<std::string_view> positionals;
    for (std::size_t i = 1; i < args.size(); ++i) {
        const auto token = args[i];
        if (token == "-r" || token == "--repo") {
            result.root = value_or(args, ++i, result.root);
        } else if (token == "-p" || token == "--project") {
            result.project = value_or(args, ++i);
        } else if (token == "-j" || token == "--json")
            result.json = true;
        else
            positionals.push_back(token);
    }
    if (!positionals.empty()) result.from = positionals.front();
    if (positionals.size() > 1) result.to = positionals.at(1);
    return result;
}
constexpr std::array<std::string_view, 3> kEvidence{"explicit", "structural", "semantic"};
std::string_view evidence_name(const Link& link) {
    return kEvidence.at(static_cast<std::size_t>(link.evidence));
}
Json link_json(const Link& link) {
    Json row{{"from", link.from.value},
             {"to", link.to},
             {"confidence", link.confidence},
             {"evidence", evidence_name(link)}};
    if (link.ratified) row["ratified"] = *link.ratified;
    return row;
}
std::string link_flags(const Link& link) {
    return "  [" + std::string(evidence_name(link)) +
           " conf=" + lapilli::js_math::js_to_fixed(link.confidence, 2);
}
// Only the text view resolves headings, with the last duplicate id winning.
Output list_links(const spec::RatifyLinkRequest& request, bool json) {
    if (json) {
        auto rows = Json::array();
        for (const auto& link : request.links) rows.push_back(link_json(link));
        return Output{.output = lapilli::json::stringify(Json{{"links", std::move(rows)}}, 2)};
    }
    if (request.links.empty()) return Output{.output = "(no spec links)"};
    std::map<std::string, std::string> headings;
    for (const auto& clause : request.spec_clauses) headings[clause.id] = clause.heading;
    std::string text;
    for (const auto& link : request.links) {
        if (!text.empty()) text += '\n';
        text += link.from.value + " -> " + link.to;
        const auto& title = headings[link.to];
        if (!title.empty()) text += " (" + title + ")";
        text += link_flags(link) + (link.ratified.value_or(false) ? " ratified]" : "]");
    }
    return Output{.output = std::move(text)};
}
// Validation failures are normal stdout results, unlike persistence errors.
Result ratify_pair(const spec::RatifyLinkRequest& request, bool json) {
    if (request.from.empty() || request.to.empty())
        return Output{
            .output = "usage: anatomia links ratify <from-anchor> <to-clause-id> [--project <id>]",
            .exit_code = 1};
    const auto result = spec::ratify_link(request);
    if (!result) {
        const auto& error = result.error();
        if (error.code == spec::SpecError::UnknownClause ||
            error.code == spec::SpecError::MissingEndpoints)
            return Output{.output = "anatomia links ratify: " + error.message, .exit_code = 1};
        return Unexpected(Error{.message = error.message});
    }
    if (json) {
        const Json doc{{"link", link_json(result->link)},
                       {"path", result->path},
                       {"wasProposed", result->was_proposed}};
        return Output{.output = lapilli::json::stringify(doc, 2)};
    }
    std::string text = "ratified " + std::string(request.from) + " -> " + std::string(request.to);
    if (!result->was_proposed) text += " (new explicit link — not previously proposed)";
    return Output{.output = text + "\nsaved to " + result->path};
}
std::string candidate_text(std::span<const spec::PromotionCandidate> candidates,
                           const std::string& project) {
    if (candidates.empty())
        return "(no promotion candidates — no non-explicit link has a stable streak yet)";
    std::string text;
    for (const auto& entry : candidates) {
        const auto& link = entry.link;
        text += link.from.value + " -> " + link.to + link_flags(link) +
                " streak=" + lapilli::json::number_to_js_string(entry.streak) + "]\n";
    }
    text += "\nratify with: anatomia links ratify <from> <to>";
    if (!project.empty()) text += " --project " + project;
    return text;
}
// ProjectManager has already folded its analysis. Only a bare repository records here.
Expected<spec::LinkStabilityState, Error> load_observations(const LinkArgsView& args,
                                                            std::span<const Link> links) {
    if (!args.project.empty()) {
        auto state = spec::load_stability(args.root);
        if (!state) return Unexpected(Error{.message = state.error().message});
        return std::move(*state);
    }
    const auto fingerprint = project::Fingerprints{}.compute_fingerprint(args.root);
    if (!fingerprint) return Unexpected(Error{.message = fingerprint.error().message});
    auto state = spec::record_analysis(args.root, links, *fingerprint);
    if (!state) return Unexpected(Error{.message = state.error().message});
    return std::move(*state);
}
Result list_candidates(const LinkArgsView& args, std::span<const Link> links) {
    const auto state = load_observations(args, links);
    if (!state) return Unexpected(state.error());
    const auto threshold = spec::promote_streak_threshold();
    if (!threshold) return Unexpected(Error{.message = threshold.error().message});
    const auto entries = spec::promotion_candidates(*state, links, *threshold);
    if (!entries) return Unexpected(Error{.message = entries.error().message});
    if (!args.json) return Output{.output = candidate_text(*entries, args.project)};
    auto rows = Json::array();
    for (const auto& entry : *entries)
        rows.push_back(Json{{"link", link_json(entry.link)}, {"streak", entry.streak}});
    return Output{.output = lapilli::json::stringify(
                      Json{{"threshold", *threshold}, {"candidates", std::move(rows)}}, 2)};
}
Result dispatch_links(const LinkArgsView& args, const core::AnalysisContext& context) {
    spec::RatifyLinkRequest request{args.root, args.from, args.to, {}, {}};
    if (context.links) request.links = *context.links;
    if (context.spec_clauses) request.spec_clauses = *context.spec_clauses;
    if (args.action == "list") return list_links(request, args.json);
    if (args.action == "candidates") return list_candidates(args, request.links);
    return ratify_pair(request, args.json);
}
Result run_links(LinkArgsView args) {
    if (args.project.empty()) {
        core::AnalyzeOptions options;
        options.quiet = true;
        const auto context = core::analyze(args.root, options);
        if (!context) return Unexpected(Error{.message = context.error().message});
        return dispatch_links(args, *context);
    }
    auto manager = project::ProjectManager::load();
    if (!manager) return Unexpected(Error{.message = manager.error().message});
    const auto id = manager->resolve_id(args.project);
    if (!id) return Unexpected(Error{.message = id.error().message});
    const auto project = manager->get(*id);
    if (!project) return Unexpected(Error{.message = "Unknown project: " + *id});
    args.root = project->root_path;
    const auto context = manager->get_context(*id);
    if (!context) return Unexpected(Error{.message = context.error().message});
    return dispatch_links(args, **context);
}
} // namespace
Result cmd_links(Arguments args) {
    const auto options = parse_links(args);
    if (options.action != "list" && options.action != "ratify" && options.action != "candidates")
        return Unexpected(Error{.message = "anatomia: Unknown links action \"" +
                                           std::string(options.action) +
                                           "\". Expected: list | ratify | candidates"});
    obs::init_vestigium({.capture_console = false});
    obs::install_crash_logging();
    Json context{{"subcommand", "links"},
                 {"project", options.project.empty() ? Json(nullptr) : Json(options.project)},
                 {"project_action", nullptr},
                 {"repo", options.root}};
    obs::vg_write("info", "anatomia cli start", context);
    const auto run = [&] {
        // Keep the immutable argument storage alive until the span completes.
        return run_links(options);
    };
    auto result = obs::observe_request(
        "cli", "links", [&] { return obs::with_vg_span("cli.links", context, run); },
        obs::caller_from_env(),
        [](const Result& output) { return output && output->exit_code == 0 ? 200 : 500; });
    const auto status = result ? result->exit_code : result.error().exit_code;
    context["exit_code"] = status;
    obs::vg_write(status == 0 ? "info" : "warn", "anatomia cli exit", context);
    obs::vg_shutdown();
    return result;
}
} // namespace anatomia::cli
