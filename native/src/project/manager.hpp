#pragma once

#include "common/expected.hpp"
#include "core/analyze.hpp"
#include "project/types.hpp"

#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::project {

class ProjectRegistry;
class AnalysisCache;

// Registry location and reusable options applied to each project analysis.
struct ProjectManagerOptions {
    std::optional<std::string> home_dir;
    core::AnalyzeOptions analyze_options;
};

// Origin of the effective spec directories, including the absence of any source.
struct SpecConfigStatus {
    enum class Source { Configured, Auto, Root, Missing };
    Source source = Source::Missing;
    std::optional<std::vector<std::string>> dirs;
};

// Snapshot counters and optional health data shown before full context retrieval.
struct SummaryCounts {
    std::size_t files = 0;
    std::size_t functions = 0;
    std::size_t nodes = 0;
    std::size_t edges = 0;
    std::size_t domains = 0;
    std::size_t links = 0;
    std::optional<std::vector<Json>> warnings;
    std::optional<Json> domain_health;
};

// Diagnostic carried to the adapter when a project operation fails.
struct ProjectError {
    std::string message;
};

template <class T>
using ProjectResult = Expected<T, ProjectError>;

// Thread-safety: thread-compatible, non-reentrant. Use one serialized caller per manager.
// A stale refresh owns the analysis session until the next access joins it.
// Do not keep a mutable registry or cache borrow across manager operations.
class ProjectManager {
public:
    using Context = std::shared_ptr<const core::AnalysisContext>;
    using ArtifactBuilder = std::function<ProjectResult<Json>(const core::AnalysisContext&)>;

    // Start with an empty registry. Use load() to read the persistent one.
    explicit ProjectManager(ProjectManagerOptions options = ProjectManagerOptions{});
    // Take ownership of an existing registry.
    ProjectManager(ProjectRegistry registry,
                   ProjectManagerOptions options = ProjectManagerOptions{});
    ~ProjectManager() noexcept;
    // Transfer the complete registry and cache state together.
    ProjectManager(ProjectManager&&) noexcept;
    ProjectManager& operator=(ProjectManager&& other) noexcept;
    ProjectManager(const ProjectManager&) = delete;
    ProjectManager& operator=(const ProjectManager&) = delete;

    // Read the registry from the resolved Anatomia home.
    [[nodiscard]] static ProjectResult<ProjectManager> load(
        ProjectManagerOptions options = ProjectManagerOptions{});
    // Persist the registry and return its path.
    [[nodiscard]] ProjectResult<std::string> save() const;
    [[nodiscard]] ProjectRegistry& registry() &;
    [[nodiscard]] AnalysisCache& cache() &;
    // Register a project and persist its settings.
    [[nodiscard]] ProjectResult<Project> add_project(const ProjectInput& input);
    // Set explicit read roots or clear them to allow automatic discovery.
    [[nodiscard]] ProjectResult<Project> update_spec_dirs(
        std::string_view id, const std::optional<std::vector<std::string>>& dirs);
    // Set or clear the single repository-owned write root.
    [[nodiscard]] ProjectResult<Project> update_knowledge_write_root(
        std::string_view id, const std::optional<std::string>& root);
    // Report whether the registry contained the removed id.
    [[nodiscard]] ProjectResult<bool> remove_project(std::string_view id);
    // Return projects in registry order.
    [[nodiscard]] std::vector<Project> list() const;
    // Look up a registered project without starting analysis.
    [[nodiscard]] std::optional<Project> get(std::string_view id) const;
    // Return the default id, if one has been selected.
    [[nodiscard]] std::optional<std::string> selected() const;
    // Set the active project for subsequent requests.
    [[nodiscard]] ProjectResult<std::monostate> select(std::string_view id);
    // The configured ontology directory while it exists. A missing one is reported once.
    [[nodiscard]] std::optional<std::string> effective_ontology_dir(const Project& project);
    // Resolve an explicit or selected id and verify that it exists.
    [[nodiscard]] ProjectResult<std::string> resolve_id(
        std::optional<std::string_view> id = std::nullopt) const;
    // Reuse a fresh full result where possible. Partial results are never persisted.
    [[nodiscard]] ProjectResult<Context> analyze_project(
        std::optional<std::string_view> id = std::nullopt,
        const std::optional<core::AnalysisScope>& scope = std::nullopt);
    // Resolve configured, automatic or root-based spec discovery.
    [[nodiscard]] ProjectResult<SpecConfigStatus> ensure_spec_config(
        std::optional<std::string_view> id = std::nullopt);
    // Read summary counts with optional stale-while-revalidate behavior.
    [[nodiscard]] ProjectResult<SummaryCounts> summary(
        std::optional<std::string_view> id = std::nullopt, bool stale = false);
    // Retrieve a full analysis, triggering it on the first request.
    [[nodiscard]] ProjectResult<Context> get_context(
        std::optional<std::string_view> id = std::nullopt);
    // Compute the source and configuration fingerprint for derived caches.
    [[nodiscard]] ProjectResult<std::string> fingerprint(
        std::optional<std::string_view> id = std::nullopt);
    // Build a serializable artifact on a miss of the project, name and fingerprint key.
    [[nodiscard]] ProjectResult<Json> cached_artifact(std::optional<std::string_view> id,
                                                      std::string_view name,
                                                      const ArtifactBuilder& build);

private:
    struct State;
    std::unique_ptr<State> state_;
};

} // namespace anatomia::project
