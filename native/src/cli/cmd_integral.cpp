// @spec Integral Search — 3 層スコープ検索
#include "cli/common_args.hpp"
#include "cli/integral_view.hpp"
#include "cli/node_files.hpp"
#include "common/js/text.hpp"
#include "core/analyze.hpp"
#include "integral/judge.hpp"
#include "integral/report_json.hpp"
#include "knowledge/application/manager_port.hpp"
#include "knowledge/application/service.hpp"
#include "project/manager.hpp"
#include "scenes/canonical.hpp"

#include <lapilli/text.hpp>

#include <utility>

namespace anatomia::cli {
namespace {
struct IntegralArgs {
    std::string repo;
    std::optional<std::string> project;
    std::optional<std::string> entry;
    std::optional<std::string> scope = "function";
    std::optional<std::string> climb;
    std::optional<double> max_hops;
    std::optional<double> max_nodes;
    bool judge = false;
    bool json = false;
};

// Everything the search needs. A stale or missing scene manifest ends the command instead.
struct Inputs {
    std::shared_ptr<const core::AnalysisContext> context;
    std::string fingerprint = "nofp";
    integral::SceneModel scenes = integral::empty_scene_model();
    std::optional<std::string> refusal;
};

Expected<IntegralArgs, Error> parse_integral(Arguments args) {
    IntegralArgs out;
    const auto defaults = parse_common("integral", {});
    if (!defaults) return Unexpected{defaults.error()};
    out.repo = defaults->repo;
    const auto next = [&args]() -> std::optional<std::string> {
        if (args.empty()) return std::nullopt;
        std::string word{args.front()};
        args = args.subspan(1);
        return word;
    };
    while (const auto flag = next()) {
        if (*flag == "--repo" || *flag == "-r")
            out.repo = next().value_or(out.repo);
        else if (*flag == "--project" || *flag == "-p")
            out.project = next();
        else if (*flag == "--entry" || *flag == "-e")
            out.entry = next();
        else if (*flag == "--scope" || *flag == "-s")
            out.scope = next();
        else if (*flag == "--climb")
            out.climb = next();
        else if (*flag == "--max-hops")
            out.max_hops = js::parse_int(next().value_or(""));
        else if (*flag == "--max-nodes")
            out.max_nodes = js::parse_int(next().value_or(""));
        else if (*flag == "--judge")
            out.judge = true;
        else if (*flag == "--json" || *flag == "-j")
            out.json = true;
    }
    return out;
}

// The scenes of the project's canonical manifest, which has to describe the current sources.
void load_scenes(Inputs& inputs, const std::shared_ptr<project::ProjectManager>& manager,
                 const std::string& id) {
    const auto unavailable = [&](const std::string& reason) {
        inputs.refusal = "scene manifest unavailable: " + reason;
    };
    auto port = knowledge::knowledge_port_from_manager(manager, id);
    if (!port) return unavailable(port.error().message);
    auto service = knowledge::KnowledgeApplicationService::create(std::move(*port));
    if (!service) return unavailable(service.error().message);
    const auto inspection = service->scenes().query();
    if (!inspection) return unavailable(inspection.error().message);
    if (inspection->stale)
        inputs.refusal =
            "scene manifest is stale: " + lapilli::text::js_join(inspection->stale_reasons, ", ");
    else
        inputs.scenes = scenes::scene_model_from_inspection(*inspection);
}

Expected<Inputs, Error> load_inputs(const IntegralArgs& options) {
    Inputs inputs;
    if (!options.project || options.project->empty()) {
        auto context = core::analyze(options.repo);
        if (!context) return Unexpected{Error{context.error().message}};
        inputs.context = std::make_shared<core::AnalysisContext>(std::move(*context));
        return inputs;
    }
    auto loaded = project::ProjectManager::load();
    if (!loaded) return Unexpected{Error{loaded.error().message}};
    const auto manager = std::make_shared<project::ProjectManager>(std::move(*loaded));
    const auto id = manager->resolve_id(options.project);
    if (!id) return Unexpected{Error{id.error().message}};
    const auto context = manager->get_context(*id);
    if (!context) return Unexpected{Error{context.error().message}};
    inputs.context = *context;
    const auto fingerprint = manager->fingerprint(*id);
    if (!fingerprint) return Unexpected{Error{fingerprint.error().message}};
    inputs.fingerprint = *fingerprint;
    load_scenes(inputs, manager, *id);
    return inputs;
}

Result run_search(const IntegralArgs& options) {
    if (!options.entry || options.entry->empty())
        return Output{
            "usage: anatomia integral --entry <ref> [--scope function|domain|scene] "
            "[--judge]",
            1};
    const auto inputs = load_inputs(options);
    if (!inputs) return Unexpected{inputs.error()};
    if (inputs->refusal) return Output{*inputs->refusal, 1};
    // The report repeats the range with the keys in this order.
    auto range = Json::object();
    if (options.climb) range["climb"] = *options.climb;
    if (options.max_hops) range["maxHops"] = *options.max_hops;
    if (options.max_nodes) range["maxNodes"] = *options.max_nodes;
    integral::RunIntegralOptions search;
    search.scenes = &inputs->scenes;
    search.fingerprint = inputs->fingerprint;
    std::optional<integral::ProviderJudge> judge;
    if (options.judge) {
        auto resolved = integral::resolve_judge();
        if (!resolved) return Unexpected{Error{resolved.error().message}};
        judge = std::move(*resolved);
        search.llm = judge->ask;
        search.model_id = judge->model_id;
        search.cache = judge->cache.get();
    }
    const auto report =
        search_entry(*inputs->context, *options.entry, options.scope, range, std::move(search));
    if (!report) {
        // The provider's own message is the exception that Node reports.
        if (judge && judge->failure->message) return Unexpected{Error{*judge->failure->message}};
        return Unexpected{report.error()};
    }
    if (options.json) return json_output(integral::report_json(*report));
    return Output{integral_text(*report)};
}
} // namespace

Result cmd_integral(Arguments args) {
    const auto options = parse_integral(args);
    if (!options) return Unexpected{options.error()};
    return crash_on_error(observed("integral", {}, options->repo, options->project,
                                   [&] { return run_search(*options); }));
}
} // namespace anatomia::cli
