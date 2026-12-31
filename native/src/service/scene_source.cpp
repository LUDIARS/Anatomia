// Domain: delivery-surface
// @spec scene.graph.read
#include "service/scene_source.hpp"

#include "core/analyze.hpp"
#include "knowledge/base/write_root.hpp"
#include "knowledge/inspection.hpp"
#include "knowledge/persistence.hpp"
#include "knowledge/scene/derive.hpp"
#include "knowledge/scene/inventory.hpp"
#include "knowledge/scene/project_reader.hpp"
#include "knowledge/scene/reader.hpp"
#include "knowledge/sync.hpp"
#include "screens/detect.hpp"

#include <lapilli/fs.hpp>

#include <exception>
#include <filesystem>
#include <map>
#include <optional>
#include <string_view>
#include <system_error>
#include <utility>

namespace anatomia::service {
namespace {
using knowledge::KnowledgeError;
using Problem = Unexpected<SceneProblem>;

// Where the records of a project are.
struct Place {
    knowledge::SceneKnowledgePaths paths;
    // Whether the project has a folder for records. Without one nothing can have been stored, and
    // the paths name the folder that it would get.
    bool exists = true;
};

Expected<Place, SceneProblem> place_of(const project::Project& project) {
    std::error_code error;
    if (!std::filesystem::is_directory(lapilli::fs::from_utf8(project.root_path), error))
        return Problem(SceneProblem::Unreadable);
    const auto root = knowledge::resolve_knowledge_write_root(
        {.root_path = project.root_path,
         .knowledge_write_root = project.knowledge_write_root,
         .spec_dirs = project.spec_dirs});
    if (root || root.error().code != knowledge::WriteRootError::Unavailable) {
        auto paths = knowledge::scene_knowledge_paths(project);
        if (!paths) return Problem(SceneProblem::Unreadable);
        return Place{.paths = std::move(*paths)};
    }
    const auto at = [](std::string_view folder, std::string_view child) {
        return knowledge::detail::artifact_path(folder, child);
    };
    const auto spec = at(project.root_path, "spec");
    return Place{
        .paths = {.write_root = spec,
                  .knowledge_log_path =
                      at(spec, "data/domain-map/" + project.id + ".knowledge.jsonl"),
                  .generated_root = at(spec, "data/generated/anatomia"),
                  .manifest_path = at(spec, "data/generated/anatomia/scene-manifest.json")},
        .exists = false};
}

// The files outside the records, and the approved links. The same value as the stored one while
// nothing changes.
std::optional<std::string> revision_of(const project::Project& project, const Place& place) {
    try {
        auto revision = knowledge::detail::scene_revision_from(
            project,
            knowledge::detail::projection_source_stamp(project.root_path, place.paths.write_root));
        if (revision) return std::move(*revision);
    } catch (const std::exception&) {
        // A file went away while it was read.
    }
    return std::nullopt;
}

Expected<StoredScenes, SceneProblem> read_stored(const project::Project& project) {
    const auto place = place_of(project);
    if (!place) return Problem(place.error());
    if (!place->exists) return StoredScenes{};
    // The head of the log itself: a stale manifest names an older one.
    auto head = knowledge::detail::inspect_head(place->paths.knowledge_log_path);
    if (!head) return Problem(SceneProblem::Unreadable);
    StoredScenes out;
    out.knowledge_head = std::move(*head);
    auto stored = knowledge::read_project_scene_inspection(project);
    if (!stored) {
        if (stored.error().code == KnowledgeError::Missing) return out;
        return Problem(SceneProblem::Unreadable);
    }
    out.present = true;
    out.source_revision = std::move(stored->manifest.source_revision);
    out.stale_reasons = std::move(stored->stale_reasons);
    out.scenes = std::move(stored->scenes);
    return out;
}

// Whether the analysis no longer describes the files of the project.
bool outdated(const project::AnalysisDesk& desk, const project::Project& project,
              const project::DeskAnalysis& analysis) {
    const auto latest = desk.latest(project.id);
    return latest && (latest->stale || latest->analysis->fingerprint != analysis.fingerprint);
}

// The current screens, matched with the stored scenes so that ids live on and lost scenes stay
// as tombstones.
Expected<std::vector<knowledge::SceneDefinitionSeed>, SceneProblem> define(
    const project::Project& project, const core::AnalysisContext& context,
    const std::string& revision, const std::string& manifest_path) {
    const auto screens = screens::detect_screens(context);
    if (!screens) return Problem(SceneProblem::Unreadable);
    auto current = knowledge::inventory_screen_scenes(project.id, context, *screens, revision);
    if (!current) return Problem(SceneProblem::Unreadable);
    const auto previous = knowledge::read_scene_manifest(manifest_path);
    if (previous) {
        return knowledge::reconcile_scene_inventory(
            knowledge::inventory_from_manifest(previous->manifest), *current);
    }
    if (previous.error().code != KnowledgeError::Missing) return Problem(SceneProblem::Unreadable);
    return std::move(*current);
}

// The scenes with the names and descriptions that people wrote for them.
Expected<std::vector<SceneRow>, SceneProblem> annotate(
    std::vector<knowledge::CanonicalScene> scenes, const std::string& write_root) {
    auto notes = knowledge::read_scene_annotations(
        knowledge::detail::artifact_path(write_root, "data/scene-annotations"));
    if (!notes) return Problem(SceneProblem::Unreadable);
    std::map<std::string, knowledge::SceneAnnotation> by_scene;
    for (auto& note : *notes) by_scene.insert_or_assign(note.scene_id, std::move(note));
    std::vector<SceneRow> out;
    out.reserve(scenes.size());
    for (auto& scene : scenes) {
        SceneRow row{std::move(scene), std::nullopt};
        if (const auto note = by_scene.find(row.id); note != by_scene.end())
            row.annotation = note->second;
        out.push_back(std::move(row));
    }
    return out;
}

Expected<SceneSet, SceneProblem> derive(const project::Project& project,
                                        const core::AnalysisContext& context, const Place& place,
                                        const std::string& revision) {
    const auto state = knowledge::detail::read_local_state(place.paths.knowledge_log_path);
    if (!state) return Problem(SceneProblem::Unreadable);
    const auto definitions = define(project, context, revision, place.paths.manifest_path);
    if (!definitions) return Problem(definitions.error());
    auto graph = knowledge::derive_canonical_scene_graph(
        {project.id, revision, context, *definitions, *state});
    // What is left to fail here is an ambiguous reference or an id that two scenes share.
    if (!graph) return Problem(SceneProblem::Conflict);
    auto scenes = annotate(std::move(graph->scenes), place.paths.write_root);
    if (!scenes) return Problem(scenes.error());
    return SceneSet{.source_revision = revision, .scenes = std::move(*scenes)};
}

// The files are read again on the way, so a change since the analysis may spoil the scenes or make
// them fail. Then it is the change that gets reported.
Expected<SceneSet, SceneProblem> derive_current(const project::AnalysisDesk& desk,
                                                const project::Project& project,
                                                const project::DeskAnalysis& analysis) {
    const auto place = place_of(project);
    if (!place) return Problem(place.error());
    const auto revision = revision_of(project, *place);
    if (!revision) return Problem(SceneProblem::Unreadable);
    Expected<SceneSet, SceneProblem> out = Problem(SceneProblem::Unreadable);
    try {
        out = derive(project, *analysis.context, *place, *revision);
    } catch (const std::exception&) {
        // A file cannot be read any more.
    }
    const auto after = revision_of(project, *place);
    if (after != revision || outdated(desk, project, analysis))
        return Problem(SceneProblem::SourceChanged);
    return out;
}
} // namespace

SceneSource make_scene_source(const project::AnalysisDesk& desk) {
    return {
        .read = [](const project::Project& project) { return read_stored(project); },
        .derive = [&desk](const project::Project& project, const project::DeskAnalysis& analysis,
                          const StoredScenes&) { return derive_current(desk, project, analysis); }};
}

} // namespace anatomia::service
