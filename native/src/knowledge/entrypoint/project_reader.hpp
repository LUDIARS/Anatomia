#pragma once

#include "knowledge/entrypoint/types.hpp"
#include "knowledge/error.hpp"

#include <optional>
#include <string>
#include <vector>

namespace anatomia::project {
struct Project;
} // namespace anatomia::project

namespace anatomia::knowledge {

// Resolve all entry-point reads relative to the project's chosen write root.
struct EntryPointKnowledgePaths {
    std::string write_root;
    std::string knowledge_log_path;
    std::string generated_root;
    std::string manifest_path;
};

// Keep the saved manifest and the reasons it may require synchronization.
struct EntryPointInspection {
    std::optional<EntryPointGraphManifest> manifest;
    std::optional<std::string> knowledge_head;
    std::string source_revision;
    bool stale = false;
    std::vector<std::string> stale_reasons;
};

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
