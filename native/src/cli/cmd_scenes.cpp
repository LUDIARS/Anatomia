// @spec シーン導出 (derived scenes)
#include "cli/common_args.hpp"
#include "core/analyze.hpp"
#include "knowledge/application/manager_port.hpp"
#include "knowledge/application/service.hpp"
#include "knowledge/json.hpp"
#include "project/manager.hpp"
#include "project/paths.hpp"
#include "scenes/json.hpp"
#include "scenes/store.hpp"
#include "screens/detect.hpp"

#include <lapilli/text.hpp>

namespace anatomia::cli {
namespace {
using lapilli::text::js_join;

knowledge::KnowledgeResult<knowledge::SceneInspection> inspect(project::ProjectManager& manager,
                                                               std::string_view id) {
    auto port = knowledge::knowledge_port_from_manager(manager, id);
    if (!port) return Unexpected{port.error()};
    auto service = knowledge::KnowledgeApplicationService::create(std::move(*port));
    if (!service) return Unexpected{service.error()};
    return service->scenes().query();
}

std::string canonical_text(const knowledge::SceneInspection& inspection) {
    const auto& manifest = inspection.manifest;
    auto text = "シーン: " + std::to_string(inspection.scenes.size()) +
                " canonical scenes — head " + manifest.knowledge_head + "\nsource " +
                manifest.source_revision + " / schema " +
                std::to_string(knowledge::SceneManifest::kProjectionSchema);
    if (inspection.stale) text += " / STALE: " + js_join(inspection.stale_reasons, ", ");
    for (const auto& scene : inspection.scenes)
        text += "\n  [" + scene.kind + "] " + scene.id + "  direct " +
                std::to_string(scene.entry_code_symbol_ids.size()) + " / reached " +
                std::to_string(scene.reached_code_symbol_ids.size()) + "  domains: " +
                (scene.active_domain_ids.empty() ? "-" : js_join(scene.active_domain_ids, ", ")) +
                "  source: " + scene.source_anchor.path + ":" +
                std::to_string(scene.source_anchor.start_line);
    return text;
}

// Registered projects read the revision-checked manifest and never derive scenes here.
Result canonical_scenes(const CommonArgs& args) {
    auto manager = project::ProjectManager::load();
    if (!manager) return Unexpected{Error{manager.error().message}};
    const auto id = manager->resolve_id(args.project);
    if (!id) return Unexpected{Error{id.error().message}};
    const auto inspection = inspect(*manager, *id);
    if (!inspection) return Output{"scene manifest unavailable: " + inspection.error().message, 1};
    const int exit_code = inspection->stale ? 1 : 0;
    if (args.json) return json_output(knowledge::encode(*inspection), exit_code);
    return Output{canonical_text(*inspection), exit_code};
}

std::string derived_text(const scenes::DerivedSceneGraph& derived, std::size_t manual,
                         const lapilli::Json& encoded, std::size_t merged) {
    const auto& summary = derived.summary;
    auto text = "シーン: " + std::to_string(merged) + " scenes (derived " +
                std::to_string(summary.total) + ", manual " + std::to_string(manual) + ") — " +
                std::to_string(summary.transitions) + " transitions, " +
                std::to_string(summary.domains_covered) + " domains covered";
    std::size_t index = 0;
    for (const auto& scene : derived.scenes) {
        const auto kind = encoded.at("scenes").at(index++).at("kind").get<std::string>();
        text += "\n  [" + kind + "] " + scene.id +
                "  domains: " + (scene.domains.empty() ? "-" : js_join(scene.domains, ", "));
        if (!scene.transitions.empty()) text += "  → " + js_join(scene.transitions, ", ");
        text += "  fns " + std::to_string(scene.entry_functions) + "/" +
                std::to_string(scene.reached_functions);
    }
    return text;
}

Result derived_scenes(const CommonArgs& args) {
    const auto context = core::analyze(args.repo);
    if (!context) return Unexpected{Error{context.error().message}};
    const auto screens = screens::detect_screens(*context);
    if (!screens) return Unexpected{Error{std::string{screens::to_string(screens.error())}}};
    scenes::DeriveOptions options;
    if (args.scene_max_depth) options.max_depth = static_cast<double>(*args.scene_max_depth);
    const auto derived = scenes::derive_scenes(*context, *screens, options);
    if (!derived) return Unexpected{Error{derived.error().message}};
    const auto manual = scenes::load_scene_records(args.repo, project::path::basename(args.repo));
    const auto layers = scenes::scene_layers_json(*derived, manual);
    if (!layers) return Unexpected{Error{layers.error().message}};
    if (args.json) return json_output(*layers);
    return Output{
        derived_text(*derived, manual.size(), layers->at("derived"), layers->at("merged").size())};
}
} // namespace

Result cmd_scenes(Arguments args) {
    const auto request = parse_common("scenes", args);
    if (!request) return Unexpected{request.error()};
    return observed("scenes", {}, request->repo, request->project, [&] {
        const bool registered = request->project && !request->project->empty();
        return registered ? canonical_scenes(*request) : derived_scenes(*request);
    });
}

} // namespace anatomia::cli
