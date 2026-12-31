#include "inspection.hpp"
#include "persistence.hpp"

namespace anatomia::knowledge {

KnowledgeResult<std::string> compute_scene_source_revision(
    const project::Project& project) noexcept {
    try {
        const auto paths = scene_knowledge_paths(project);
        if (!paths) return Unexpected{paths.error()};
        return detail::scene_revision_from(
            project, detail::projection_source_stamp(project.root_path, paths->write_root));
    } catch (const std::exception& ex) {
        return detail::knowledge_failure(KnowledgeError::Io, ex.what());
    }
}
KnowledgeResult<SceneInspection> read_project_scene_inspection(
    const project::Project& project) noexcept {
    try {
        auto paths = scene_knowledge_paths(project);
        if (!paths) return Unexpected{paths.error()};
        auto head = detail::inspect_head(paths->knowledge_log_path);
        if (!head) return Unexpected{head.error()};
        auto revision = compute_scene_source_revision(project);
        if (!revision) return Unexpected{revision.error()};
        SceneManifestExpectation expected;
        expected.project_id = project.id;
        if (*head)
            expected.knowledge_head = std::move(**head);
        else
            expected.knowledge_head = nullptr;
        expected.source_revision = std::move(*revision);
        return detail::inspect_scene_projection(*paths, expected);
    } catch (const std::exception& ex) {
        return detail::knowledge_failure(KnowledgeError::Io, ex.what());
    }
}
} // namespace anatomia::knowledge
