#include "knowledge/entrypoint/project_reader.hpp"

#include "knowledge/inspection.hpp"
#include "knowledge/manifest.hpp"
#include "knowledge/persistence.hpp"

#include <lapilli/fs.hpp>

namespace anatomia::knowledge {
KnowledgeResult<EntryPointKnowledgePaths> entry_point_knowledge_paths(
    const project::Project& project) {
    auto paths = detail::inspection_paths(project, "entry-point");
    if (!paths) return Unexpected{paths.error()};
    return EntryPointKnowledgePaths{
        paths->write_root, paths->log, paths->generated,
        detail::artifact_path(paths->generated, "entrypoint-graph.json")};
}

// An absent log skips the head comparison, but a missing manifest still needs derivation.
KnowledgeResult<EntryPointInspection> detail::inspect_entry_projection(
    const EntryPointKnowledgePaths& paths, std::optional<std::string> head,
    std::string revision) noexcept {
    try {
        EntryPointInspection result;
        result.knowledge_head = std::move(head);
        result.source_revision = std::move(revision);
        const auto bytes = read_optional(lapilli::fs::from_utf8(paths.manifest_path));
        if (!bytes) {
            result.stale_reasons.emplace_back("entry-point graph not derived");
        } else {
            result.manifest = decode_entry_manifest(manifest_json(*bytes));
            if (result.manifest->source_revision != result.source_revision)
                result.stale_reasons.emplace_back("source changed since derivation");
            if (result.knowledge_head && *result.knowledge_head != result.manifest->knowledge_head)
                result.stale_reasons.emplace_back("knowledge head moved");
        }
        result.stale = !result.stale_reasons.empty();
        return result;
    } catch (const std::filesystem::filesystem_error& ex) {
        return knowledge_failure(KnowledgeError::Io, ex.what());
    } catch (const std::exception& ex) {
        return knowledge_failure(KnowledgeError::InvalidInput, ex.what());
    }
}
} // namespace anatomia::knowledge
