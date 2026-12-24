#include "inspection.hpp"

#include "knowledge/base/write_root.hpp"
#include "knowledge/log.hpp"
#include "knowledge/persistence.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/text.hpp>

namespace anatomia::knowledge::detail {
namespace {
bool valid_project_id(std::string_view id) {
    constexpr std::string_view kFirst = "abcdefghijklmnopqrstuvwxyz0123456789";
    return !id.empty() && kFirst.contains(id.front()) &&
           id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789._~-") ==
               std::string_view::npos;
}
} // namespace

std::string artifact_path(std::string_view root, std::string_view child) {
    return lapilli::fs::to_utf8(
        (lapilli::fs::from_utf8(root) / lapilli::fs::from_utf8(child)).lexically_normal());
}

KnowledgeResult<InspectionPaths> inspection_paths(const project::Project& project,
                                                  std::string_view feature) {
    if (!valid_project_id(project.id))
        return knowledge_failure(
            KnowledgeError::InvalidInput,
            std::string{feature} + " knowledge requires a lowercase path-safe project id");
    auto resolved = resolve_knowledge_write_root(
        {project.root_path, project.knowledge_write_root, project.spec_dirs});
    if (!resolved) return knowledge_failure(KnowledgeError::InvalidInput, resolved.error().message);
    return InspectionPaths{
        *resolved, artifact_path(*resolved, "data/domain-map/" + project.id + ".knowledge.jsonl"),
        artifact_path(*resolved, "data/generated/anatomia")};
}
KnowledgeResult<std::optional<std::string>> inspect_head(std::string_view path) {
    const auto bytes = read_optional(lapilli::fs::from_utf8(path));
    if (!bytes) return std::optional<std::string>{};
    auto state = replay_knowledge_log(lapilli::text::sanitize_utf8(*bytes));
    if (!state) return Unexpected{state.error()};
    return std::move(state->head);
}
std::string source_revision_from(std::string_view fingerprint, std::string_view extension) {
    std::string material{fingerprint};
    material.push_back('\0');
    material.append(extension);
    return sha256_digest(material);
}
} // namespace anatomia::knowledge::detail
