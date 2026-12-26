#include "knowledge/scene/project_reader.hpp"

#include "knowledge/inspection.hpp"
#include "knowledge/persistence.hpp"
#include "knowledge/scene/reader.hpp"
#include "spec/persist.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/text.hpp>

namespace anatomia::knowledge {
KnowledgeResult<SceneKnowledgePaths> scene_knowledge_paths(const project::Project& project) {
    auto paths = detail::inspection_paths(project, "scene");
    if (!paths) return Unexpected{paths.error()};
    return SceneKnowledgePaths{paths->write_root, paths->log, paths->generated,
                               detail::artifact_path(paths->generated, "scene-manifest.json")};
}

KnowledgeResult<std::string> detail::scene_revision_from(const project::Project& project,
                                                         std::string_view fingerprint) noexcept {
    try {
        const auto path = artifact_path(project.root_path, spec::kSpecLinksRel);
        const auto links = read_optional(lapilli::fs::from_utf8(path));
        return source_revision_from(fingerprint,
                                    links ? lapilli::text::sanitize_utf8(*links) : "<missing>");
    } catch (const std::exception& ex) {
        return knowledge_failure(KnowledgeError::Io, ex.what());
    }
}

KnowledgeResult<SceneInspection> detail::inspect_scene_projection(
    const SceneKnowledgePaths& paths, const SceneManifestExpectation& expectation) noexcept {
    try {
        auto notes =
            read_scene_annotations(artifact_path(paths.write_root, "data/scene-annotations"));
        if (!notes) return Unexpected{notes.error()};
        return read_scene_manifest(paths.manifest_path, expectation, *notes);
    } catch (const std::exception& ex) {
        return knowledge_failure(KnowledgeError::Io, ex.what());
    }
}
} // namespace anatomia::knowledge
