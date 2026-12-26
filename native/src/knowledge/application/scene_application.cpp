#include "knowledge/application/scene_application.hpp"

#include "knowledge/persistence.hpp"
#include "knowledge/scene/derive.hpp"
#include "knowledge/scene/inventory.hpp"
#include "knowledge/scene/project_reader.hpp"
#include "knowledge/scene/reader.hpp"
#include "project/types.hpp"
#include "screens/detect.hpp"

namespace anatomia::knowledge {
SceneKnowledgeApplication::SceneKnowledgeApplication(KnowledgeProjectPort port,
                                                     DomainKnowledgeApplication domains)
    : port_(std::move(port)), domains_(std::move(domains)) {}
KnowledgeResult<SceneInspection> SceneKnowledgeApplication::query() const {
    return read_project_scene_inspection(*port_.project);
}
KnowledgeResult<SceneSyncResult> SceneKnowledgeApplication::sync(const SceneSyncApproval& request) {
    if (!request.confirm_sync)
        return detail::knowledge_failure(KnowledgeError::InvalidInput,
                                         "scene sync requires confirmSync=true");
    const auto& project = *port_.project;
    const auto paths = scene_knowledge_paths(project);
    if (!paths) return Unexpected{paths.error()};
    const auto state = domains_.state();
    if (!state) return Unexpected{state.error()};
    if (request.expected_head != state->head)
        return detail::knowledge_failure(KnowledgeError::HeadConflict,
                                         "scene sync head conflict: expected " +
                                             request.expected_head.value_or("null") + ", got " +
                                             state->head.value_or("null"));
    const auto loaded = port_.context();
    if (!loaded) return Unexpected{loaded.error()};
    if (!*loaded) return detail::knowledge_failure(KnowledgeError::Analysis, "no analysis context");
    const auto& ctx = **loaded;
    const auto revision = compute_scene_source_revision(project);
    if (!revision) return Unexpected{revision.error()};
    const auto detected = screens::detect_screens(ctx);
    if (!detected)
        return detail::knowledge_failure(KnowledgeError::Analysis,
                                         std::string{screens::to_string(detected.error())});
    auto current = inventory_screen_scenes(project.id, ctx, *detected, *revision);
    if (!current) return Unexpected{current.error()};
    const auto previous = read_scene_manifest(paths->manifest_path);
    if (previous)
        *current = reconcile_scene_inventory(inventory_from_manifest(previous->manifest), *current);
    else if (previous.error().code != KnowledgeError::Missing)
        return Unexpected{previous.error()};
    auto graph = derive_canonical_scene_graph({project.id, *revision, ctx, *current, *state});
    if (!graph) return Unexpected{graph.error()};
    return sync_canonical_scenes({std::move(*graph), paths->knowledge_log_path,
                                  paths->generated_root, state->head,
                                  [&project] { return compute_scene_source_revision(project); }});
}
} // namespace anatomia::knowledge
