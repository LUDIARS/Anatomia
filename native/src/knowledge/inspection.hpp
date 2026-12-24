#pragma once

#include "knowledge/entrypoint/project_reader.hpp"
#include "knowledge/scene/project_reader.hpp"
#include "project/types.hpp"

#include <optional>
#include <string>
#include <string_view>

namespace anatomia::knowledge::detail {
// The generator and the two readers use one root, log and data layout.
struct InspectionPaths {
    std::string write_root;
    std::string log;
    std::string generated;
};
// Resolve project-owned paths after checking the project identifier.
[[nodiscard]] KnowledgeResult<InspectionPaths> inspection_paths(const project::Project& project,
                                                                std::string_view feature);
// Join a fixed artifact name to a UTF-8 path.
[[nodiscard]] std::string artifact_path(std::string_view root, std::string_view child);
// Parse the whole log before consulting the saved projection. ENOENT alone means no head.
[[nodiscard]] KnowledgeResult<std::optional<std::string>> inspect_head(std::string_view path);
// Stamp only the project sources that can invalidate a saved projection.
[[nodiscard]] std::string projection_source_stamp(std::string_view root,
                                                  std::string_view write_root);
// Bind the source stamp to the config revision or the exact links text, separated by NUL.
[[nodiscard]] std::string source_revision_from(std::string_view fingerprint,
                                               std::string_view extension);
// Combine the approved links on disk with a supplied source fingerprint.
[[nodiscard]] KnowledgeResult<std::string> scene_revision_from(
    const project::Project& project, std::string_view fingerprint) noexcept;
// Inspect the entry projection against a head and revision already read from the project.
[[nodiscard]] KnowledgeResult<EntryPointInspection> inspect_entry_projection(
    const EntryPointKnowledgePaths& paths, std::optional<std::string> head,
    std::string revision) noexcept;
// Read editable notes first, then apply the scene projection and its freshness checks.
[[nodiscard]] KnowledgeResult<SceneInspection> inspect_scene_projection(
    const SceneKnowledgePaths& paths, const SceneManifestExpectation& expectation) noexcept;
} // namespace anatomia::knowledge::detail
