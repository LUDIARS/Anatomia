#include "cli/common_args.hpp"
#include "cli/map_scope.hpp"
#include "core/analyze.hpp"
#include "entrypoints/detect.hpp"
#include "knowledge/domain/ux_critical.hpp"
#include "map/bundle.hpp"
#include "project/map_sources.hpp"
#include "project/paths.hpp"
#include "screens/detect.hpp"
#include "supply/plan/index.hpp"
#include "supply/plan/json.hpp"

#include <lapilli/text.hpp>

#include <algorithm>

namespace anatomia::cli {
namespace {
struct PlanArgs {
    std::string repo;
    MapScope scope;
    std::string task;
    bool json = false;
    bool no_llm = false;
    bool map = true;
    bool okf = false;
};

template <class T, class E>
Expected<T, Error> checked(Expected<T, E> result) {
    if (!result) return Unexpected{Error{std::string{result.error().message}}};
    return std::move(result).value();
}

// Reads one flag and its value. The result is the diagnostic, without its prefix.
std::optional<std::string> read_flag(PlanArgs& out, const std::string& flag,
                                     const std::function<std::optional<std::string>()>& next) {
    if (flag == "--task" || flag == "-t") {
        out.task = next().value_or("");
    } else if (flag == "--project" || flag == "-p" || flag == "--repo" || flag == "-r") {
        const bool project = flag == "--project" || flag == "-p";
        const auto value = next();
        if (!value || value->empty() || value->starts_with('-'))
            return project ? "plan --project requires an id" : "plan --repo requires a path";
        if (project)
            out.scope.projects.push_back(*value);
        else
            out.repo = *(out.scope.repo = *value);
    } else if (flag == "--json" || flag == "-j") {
        out.json = true;
    } else if (flag == "--no-llm") {
        out.no_llm = true;
    } else if (flag == "--hints-from-map" || flag == "--no-map") {
        out.map = flag == "--hints-from-map";
    } else if (flag == "--format") {
        const auto value = next().value_or("");
        if (value != "markdown" && value != "okf")
            return "Invalid --format \"" + value + "\". Expected: markdown | okf";
        out.okf = value == "okf";
    } else {
        return "Unknown plan option \"" + flag + "\"";
    }
    return std::nullopt;
}

Expected<PlanArgs, Error> parse(Arguments args) {
    const auto invalid = [](const std::string& message) {
        return Unexpected{Error{"anatomia: " + message}};
    };
    PlanArgs out;
    auto cwd = project::path::resolve(".");
    if (!cwd) return invalid(std::string{node_path::to_string(cwd.error())});
    out.repo = std::move(*cwd);
    const auto next = [&]() -> std::optional<std::string> {
        if (args.empty()) return std::nullopt;
        std::string word{args.front()};
        args = args.subspan(1);
        return word;
    };
    while (const auto flag = next())
        if (const auto problem = read_flag(out, *flag, next)) return invalid(*problem);
    if (lapilli::text::js_trim(out.task).empty()) return invalid("plan requires --task \"<task>\"");
    return out;
}

struct Hints {
    std::optional<supply::PlanMapHints> found;
    std::optional<std::string> note;
};
// The search is an accelerator. Its failure becomes a note and never takes the plan down.
Hints map_hints(const PlanArgs& args) {
    if (!args.map) return {};
    const auto failed = [](const std::string& reason) {
        return Hints{std::nullopt, "ドメインマップ検索を実行できませんでした: " + reason};
    };
    const auto sources = resolve_map_sources(args.scope);
    if (!sources) return failed(sources.error().message);
    if (sources->empty()) return {};
    auto hints = supply::collect_map_hints(args.task, *sources);
    if (!hints) return failed(hints.error().message);
    return {std::move(hints).value(), std::nullopt};
}

// The registered projects, or the one checkout when neither the user nor the map named any.
Expected<std::vector<supply::PlanRepo>, Error> plan_repos(const PlanArgs& args,
                                                          const std::vector<std::string>& hinted) {
    std::vector<supply::PlanRepo> out;
    const auto& requested = args.scope.projects.empty() ? hinted : args.scope.projects;
    if (requested.empty()) {
        // Resolve first: "." itself would yield an empty id.
        auto root = project::path::resolve(args.repo);
        if (!root) return Unexpected{Error{std::string{node_path::to_string(root.error())}}};
        auto id = checkout_id(*root);
        if (!id) return Unexpected{id.error()};
        core::AnalyzeOptions options;
        options.quiet = true;
        auto context = checked(core::analyze(*root, options));
        if (!context) return Unexpected{context.error()};
        out.push_back({std::move(*id), std::move(*root),
                       std::make_shared<const core::AnalysisContext>(std::move(*context)),
                       std::nullopt, std::nullopt});
        return out;
    }
    auto manager = checked(project::ProjectManager::load());
    if (!manager) return Unexpected{manager.error()};
    for (const auto& name : requested) {
        const auto id = checked(manager->resolve_id(name));
        if (!id) return Unexpected{id.error()};
        const auto project = manager->get(*id);
        if (!project) return Unexpected{Error{"Unknown project: " + *id}};
        auto context = checked(manager->get_context(*id));
        if (!context) return Unexpected{context.error()};
        out.push_back({*id, project->root_path, std::move(*context),
                       project::effective_ontology_dir(*project), project->knowledge_write_root});
    }
    return out;
}

// The detected domains that an approved UX-critical business domain covers in this repository.
Expected<std::vector<std::string>, Error> ux_critical_domains(const supply::PlanRepo& repo) {
    const auto logged =
        checked(supply::has_knowledge_log(repo.repo_path, repo.id, repo.knowledge_write_root));
    if (!logged) return Unexpected{logged.error()};
    if (!*logged) return std::vector<std::string>{};
    const auto screens = screens::detect_screens(*repo.ctx);
    if (!screens) return Unexpected{Error{std::string{screens::to_string(screens.error())}}};
    const auto entries =
        checked(entrypoints::detect_entry_points(*repo.ctx, {.screens = &*screens}));
    if (!entries) return Unexpected{entries.error()};
    knowledge::UxCriticalSurface surface;
    for (const auto& entry : entries->entries)
        if (std::ranges::contains(entry.classes, entrypoints::EntryClass::Screen))
            surface.entry_code_symbol_ids.push_back(entry.id);
    for (const auto& screen : screens->screens) surface.screen_files.push_back(screen.file);
    supply::UxCriticalBridgeInput input{
        repo.repo_path, repo.id, repo.knowledge_write_root, {}, &surface};
    if (repo.ctx->domains)
        for (const auto& detection : *repo.ctx->domains) {
            auto& row = input.detections.emplace_back();
            row.domain = detection.domain;
            for (const auto& anchor : detection.implementors)
                row.implementors.push_back(anchor.value);
        }
    return checked(supply::resolve_ux_critical_domain_names(input));
}

Result run(const PlanArgs& args) {
    auto hints = map_hints(args);
    const auto repos =
        plan_repos(args, hints.found ? hints.found->projects : std::vector<std::string>{});
    if (!repos) return Unexpected{repos.error()};
    supply::BuildPlanOptions options;
    options.no_llm = args.no_llm;
    options.map_hints = std::move(hints.found);
    options.ux_critical_domains.emplace();
    std::vector<supply::PlanRepository> targets;
    for (const auto& repo : *repos) {
        auto critical = ux_critical_domains(repo);
        if (!critical) return Unexpected{critical.error()};
        options.ux_critical_domains->set(repo.id, std::move(*critical));
        targets.push_back({repo.id, repo.repo_path});
    }
    auto plan = checked(supply::build_plan(args.task, *repos, options));
    if (!plan) return Unexpected{plan.error()};
    if (hints.note) plan->notes.push_back(*hints.note);
    const auto saved = checked(supply::save_plan(*plan, targets));
    if (!saved) return Unexpected{saved.error()};
    // Without the file, `verify --plan` has nothing to compare the finished change with.
    for (const auto& failure : saved->failed)
        plan->notes.push_back("plan を保存できませんでした (" + failure.path +
                              "): " + failure.reason);
    if (args.json) return json_output(supply::encode_plan(*plan));
    return Output{args.okf ? supply::format_plan_okf(*plan) : supply::format_plan(*plan)};
}
} // namespace

Result cmd_plan(Arguments argv) {
    const auto args = parse(argv);
    if (!args) return Unexpected{args.error()};
    const auto project = args->scope.projects.empty()
                             ? std::nullopt
                             : std::optional<std::string_view>{args->scope.projects.front()};
    return observed("plan", {}, args->repo, project, [&] { return run(*args); });
}
} // namespace anatomia::cli
