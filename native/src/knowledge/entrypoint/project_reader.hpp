#pragma once

#include "knowledge/entrypoint/types.hpp"

namespace anatomia::knowledge {

// Locate the canonical log and generated graph for a project.
[[nodiscard]] KnowledgeResult<EntryPointKnowledgePaths> entry_point_knowledge_paths(
    const project::Project& project);
// Compute the revision used to check the saved graph against project sources.
[[nodiscard]] KnowledgeResult<std::string> compute_entry_point_source_revision(
    const project::Project& project) noexcept;
// Check the stored manifest against the current head and source revision.
[[nodiscard]] KnowledgeResult<EntryPointInspection> read_project_entry_point_inspection(
    const project::Project& project) noexcept;

} // namespace anatomia::knowledge
