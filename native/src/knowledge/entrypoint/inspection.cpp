#include "knowledge/inspection.hpp"

#include "entrypoints/config.hpp"
#include "knowledge/persistence.hpp"

namespace anatomia::knowledge {

KnowledgeResult<std::string> compute_entry_point_source_revision(
    const project::Project& project) noexcept {
    try {
        const auto paths = entry_point_knowledge_paths(project);
        if (!paths) return Unexpected{paths.error()};
        const auto stamp = detail::projection_source_stamp(project.root_path, paths->write_root);
        const auto config = entrypoints::compute_entry_point_config_revision(project.root_path);
        if (!config)
            return detail::knowledge_failure(KnowledgeError::Analysis, config.error().message);
        return detail::source_revision_from(stamp, *config);
    } catch (const std::exception& ex) {
        return detail::knowledge_failure(KnowledgeError::Io, ex.what());
    }
}
KnowledgeResult<EntryPointInspection> read_project_entry_point_inspection(
    const project::Project& project) noexcept {
    try {
        const auto paths = entry_point_knowledge_paths(project);
        if (!paths) return Unexpected{paths.error()};
        auto head = detail::inspect_head(paths->knowledge_log_path);
        if (!head) return Unexpected{head.error()};
        auto revision = compute_entry_point_source_revision(project);
        if (!revision) return Unexpected{revision.error()};
        return detail::inspect_entry_projection(*paths, std::move(*head), std::move(*revision));
    } catch (const std::exception& ex) {
        return detail::knowledge_failure(KnowledgeError::Io, ex.what());
    }
}
} // namespace anatomia::knowledge
