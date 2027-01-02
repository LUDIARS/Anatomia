// @spec domains サブコマンド
#include "cli/common_args.hpp"
#include "common/environment.hpp"
#include "core/analyze.hpp"
#include "domains/authoring/document.hpp"
#include "domains/authoring/json.hpp"
#include "domains/authoring/store.hpp"
#include "domains/authoring/suggest.hpp"
#include "domains/core/ontology.hpp"
#include "domains/program/json.hpp"
#include "project/config_paths.hpp"
#include "project/manager.hpp"
#include "project/model.hpp"
#include "project/paths.hpp"

#include <lapilli/text.hpp>

#include <algorithm>
#include <array>
#include <functional>
#include <span>

namespace anatomia::cli {
namespace {
using lapilli::text::js_join;

struct DomainArgs {
    std::string_view action;
    std::string repo;
    std::optional<std::string> project;
    std::optional<std::string> dir;
    std::vector<std::string> only;
    bool no_llm = false;
    bool json = false;
    bool unclassified = false;
};

std::vector<std::string> split_names(std::string_view text) {
    std::vector<std::string> names;
    for (;;) {
        const auto comma = text.find(',');
        auto name = lapilli::text::js_trim(text.substr(0, comma));
        if (!name.empty()) names.push_back(std::move(name));
        if (comma == std::string_view::npos) return names;
        text.remove_prefix(comma + 1);
    }
}

Expected<DomainArgs, Error> parse(Arguments args) {
    constexpr std::array kActions{"draft", "list", "reconstruct", "suggest", "program"};
    DomainArgs request;
    if (!args.empty()) request.action = args.front();
    if (std::ranges::find(kActions, request.action) == kActions.end())
        return Unexpected{Error{"anatomia: Unknown domains action \"" +
                                std::string{request.action} +
                                "\". Expected: draft | list | reconstruct | suggest | program"}};
    auto cwd = project::path::resolve(".");
    if (!cwd) return Unexpected{Error{std::string{node_path::to_string(cwd.error())}}};
    request.repo = std::move(*cwd);
    bool repo_given = false;
    std::size_t i = 1;
    const auto next = [&]() -> std::optional<std::string> {
        if (++i < args.size()) return std::string{args[i]};
        return std::nullopt;
    };
    for (; i < args.size(); ++i) {
        const auto flag = args[i];
        if (flag == "--repo" || flag == "-r") {
            if (auto repo = next()) request.repo = std::move(*repo);
            repo_given = true;
        } else if (flag == "--project" || flag == "-p") {
            request.project = next();
        } else if (flag == "--dir") {
            request.dir = next();
        } else if (flag == "--only") {
            request.only = split_names(next().value_or(""));
        } else if (flag == "--no-llm") {
            request.no_llm = true;
        } else if (flag == "--unclassified") {
            request.unclassified = true;
        } else if (flag == "--json" || flag == "-j") {
            request.json = true;
        }
    }
    if (request.project && request.project->empty()) request.project.reset();
    if (request.action == "program" && request.project && repo_given)
        return Unexpected{Error{
            "anatomia: domains program accepts either --project <id> or --repo <path>, not both"}};
    return request;
}

// The registry entry named by --project. Without the flag the target is a plain repository.
struct Target {
    std::optional<project::ProjectManager> manager;
    std::string id;
    std::string repo;
    std::optional<std::string> ontology_dir;
};

Expected<Target, Error> resolve_target(const DomainArgs& args) {
    Target target;
    target.repo = args.repo;
    if (args.project) {
        auto manager = project::ProjectManager::load();
        if (!manager) return Unexpected{Error{manager.error().message}};
        auto id = manager->resolve_id(args.project);
        if (!id) return Unexpected{Error{id.error().message}};
        const auto project = manager->get(*id);
        if (!project) return Unexpected{Error{"ProjectManager: unknown project \"" + *id + "\""}};
        target.id = std::move(*id);
        target.repo = project->root_path;
        target.ontology_dir = project::detail::effective_ontology_dir(*project);
        target.manager = std::move(*manager);
    }
    return target;
}

Result list_domains(const DomainArgs& args, const Target& target) {
    auto dir = args.dir ? args.dir : target.ontology_dir;
    if (!dir)
        if (const auto plugin = anatomia::read_environment_variable("ANATOMIA_PLUGIN_DIR"))
            dir = *plugin;
    // A mistake in a directory that the operator chose is an error, one found by search is not.
    const domains::LoadEditableDomainsOptions options{.skip_invalid = !dir};
    if (!dir) {
        auto committed = domains::resolve_committed_ontology_dir(target.repo);
        if (!committed) return Unexpected{Error{committed.error().message}};
        dir = *committed ? std::move(**committed) : domains::domains_dir(target.repo);
    }
    const auto definitions = domains::load_editable_domains(*dir, options);
    if (!definitions) return Unexpected{Error{definitions.error().message}};
    auto rows = lapilli::Json::array();
    for (const auto& item : *definitions) rows.push_back(domains::authoring::editable_json(item));
    if (args.json) return json_output({{"dir", *dir}, {"domains", std::move(rows)}});
    if (rows.empty()) return Output{"(no editable domains in " + *dir + ")"};
    std::vector<std::string> lines;
    std::size_t index = 0;
    for (const auto& item : *definitions) {
        const auto& row = rows.at(index++);
        auto line = item.definition->name + "\t[" + row.at("source").get<std::string>() + "]\t" +
                    std::to_string(row.at("presetRules").size()) + " rules";
        if (item.mechanics && !item.mechanics->empty())
            line += "\tmech: " + js_join(*item.mechanics, ",");
        lines.push_back(std::move(line));
    }
    return Output{js_join(lines, "\n")};
}

void layer_lines(std::vector<std::string>& lines, const domains::ProgramDomainDiagnosis& report) {
    const auto& totals = report.totals;
    lines.push_back("program domains: " + std::to_string(totals.domains) + " (modules " +
                    std::to_string(totals.modules) + ", symbols " + std::to_string(totals.symbols) +
                    ")");
    lines.push_back("layers.json: " +
                    (report.config_present
                         ? std::to_string(report.config.layers.size()) + " rule(s)"
                         : "absent (builtin + framework + heuristic only)"));
    if (report.layers.empty()) return;
    lines.emplace_back("layers:");
    for (const auto& layer : report.layers)
        lines.push_back("  " + layer.layer + "\t" + std::to_string(layer.domain_count) +
                        " domain(s)\t" + std::to_string(layer.module_count) + " module(s)\t" +
                        std::to_string(layer.symbol_count) + " symbol(s)");
}

std::string program_text(const domains::ProgramDomainDiagnosis& report, bool unclassified_only) {
    std::vector<std::string> lines;
    if (!unclassified_only) layer_lines(lines, report);
    lines.push_back("unclassified: " + std::to_string(report.totals.unclassified_modules) +
                    " module(s), " + std::to_string(report.totals.unclassified_symbols) +
                    " symbol(s)");
    for (const auto& item : report.unclassified) {
        lines.push_back("  - " + item.module_id + "\t" + std::to_string(item.symbol_count) +
                        " symbol(s)\t" + std::string{domains::ProgramUnclassifiedModule::kReason});
        for (const auto& file : item.files) lines.push_back("      " + file);
    }
    lines.emplace_back(
        report.unclassified.empty()
            ? "  (every module has a layer — the two-layer program gate would pass)"
            : "hint: add { \"glob\": \"<path glob>\", \"layer\": \"<layer>\" } entries to "
              ".anatomia/layers.json for the files above.");
    return js_join(lines, "\n");
}

// Analyze a repository, or read the snapshot of a registered project.
Result with_target(Target& target, bool quiet,
                   const std::function<Result(const core::AnalysisContext&)>& run) {
    if (target.manager) {
        const auto context = target.manager->get_context(target.id);
        if (!context) return Unexpected{Error{context.error().message}};
        return run(**context);
    }
    core::AnalyzeOptions options;
    options.quiet = quiet;
    const auto context = core::analyze(target.repo, options);
    if (!context) return Unexpected{Error{context.error().message}};
    return run(*context);
}

Result diagnose(const DomainArgs& args, Target& target) {
    return with_target(target, true, [&](const core::AnalysisContext& context) -> Result {
        const auto report =
            domains::diagnose_program_domains({target.repo, context.functions, {}, nullptr});
        if (!report) return Unexpected{Error{report.error().message}};
        if (args.json)
            return json_output(args.unclassified ? domains::encode_unclassified(*report)
                                                 : domains::encode(*report));
        return Output{program_text(*report, args.unclassified)};
    });
}

std::string drafts_text(std::span<const domains::DomainDraft> drafts) {
    if (drafts.empty()) return "no domain suggestions";
    auto text = "domain suggestions: " + std::to_string(drafts.size());
    for (const auto& draft : drafts) {
        text += "\n- " + draft.name + ": " + draft.description;
        if (!draft.path_patterns.empty()) text += " paths=" + js_join(draft.path_patterns, ",");
        if (!draft.spec_refs.empty()) text += " specs=" + js_join(draft.spec_refs, ",");
        if (!draft.rationale.empty()) text += "\n  " + draft.rationale;
    }
    return text;
}

Result suggest(const DomainArgs& args, Target& target) {
    return with_target(target, false, [&](const core::AnalysisContext& context) -> Result {
        domains::DraftInputs inputs{context.spec_clauses.value_or(std::vector<SpecClause>{}), {}};
        for (const auto& file : context.files) inputs.file_paths.push_back(file.path);
        const auto drafts = domains::suggest_domain_drafts(
            inputs, {.no_llm = args.no_llm, .only = args.only, .model = [] {
                         return project::detail::draft_model(false);
                     }});
        if (!drafts) return Unexpected{Error{drafts.error().message}};
        if (args.json) return json_output({{"drafts", domains::encode(*drafts)}});
        return Output{drafts_text(*drafts)};
    });
}

Result run_domains(const DomainArgs& args) {
    auto target = resolve_target(args);
    if (!target) return Unexpected{target.error()};
    if (args.action == "list") return list_domains(args, *target);
    if (args.action == "program") return diagnose(args, *target);
    if (args.action == "suggest") return suggest(args, *target);
    return Output{
        "direct DomainDef write was removed; use the domain-organization Gate A/B/C "
        "workflow. Existing files remain migration inputs.",
        1};
}
} // namespace

Result cmd_domains(Arguments args) {
    const auto request = parse(args);
    if (!request) return Unexpected{request.error()};
    return observed("domains", {}, request->repo, request->project,
                    [&] { return run_domains(*request); });
}

} // namespace anatomia::cli
