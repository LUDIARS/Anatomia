// @spec 増分の仕組み（2 段）
// @spec projects.json（レジストリ）
#include "project/manager.hpp"

#include "cache/embedding.hpp"
#include "cache/instrumented.hpp"
#include "core/analysis_phases.hpp"
#include "graph/cache.hpp"
#include "obs/vestigium.hpp"
#include "project/cache.hpp"
#include "project/config_paths.hpp"
#include "project/file_cache.hpp"
#include "project/fingerprint.hpp"
#include "project/paths.hpp"
#include "project/store.hpp"
#include "spec/stability.hpp"

#include <future>
#include <map>
#include <utility>

namespace anatomia::project {
namespace {
using Context = ProjectManager::Context;
using Scope = std::optional<core::AnalysisScope>;
using Id = std::optional<std::string_view>;

std::shared_ptr<cache::ICacheStore> observed(std::string name,
                                             const cache::ResolvedTranscript& sink) {
    return cache::instrument_store(cache::create_memory_store(),
                                   {std::move(name), sink.transcript, sink.session, {}, {}})
        .store;
}

// One owner at a time. A stale summary can lend the session to a refresh job.
struct Session {
    ProjectManagerOptions options;
    cache::ResolvedTranscript observer = cache::resolve_transcript();
    AnalysisCache results;
    cache::EmbeddingContext embeddings;
    Fingerprints stamps;
    detail::ConfigResolver resolver;

    explicit Session(ProjectManagerOptions settings)
        : options(std::move(settings)), results(options.home_dir, observer) {
        auto& opts = options.analyze_options;
        opts.transcript = observer.transcript;
        opts.session = observer.session;
        opts.detection_cache = observed("detection", observer);
        opts.graph_cache = std::make_shared<graph::GraphCache>();
        opts.spec_link_cache = observed("speclink", observer);
    }

    ProjectResult<std::string> fingerprint(const Project& project) {
        const auto config = resolver.resolve(project);
        return stamps.compute_fingerprint(project.root_path, config.inputs, config.excluded);
    }

    ProjectResult<Context> run(const Project& project, const std::string& stamp,
                               const Scope& scope) {
        const auto& id = project.id;
        if (auto hit = results.get_if_fresh(id, stamp)) return hit;
        auto dir = results.dir_for(id);
        if (!dir) return Unexpected{dir.error()};
        auto config = resolver.resolve(project);
        auto opts = options.analyze_options;
        if (config.ontology) opts.plugin_dir = std::move(config.ontology);
        if (config.specs) opts.spec_dirs = std::move(config.specs);
        if (config.knowledge) opts.knowledge_write_root = std::move(config.knowledge);
        opts.prior_files = results.last_files(id);
        opts.file_cache = std::make_shared<core::FileAnalysisCache>(path::join(*dir, "files"));
        if (core::is_partial_scope(scope)) opts.scope = scope;
        auto analysis = core::analyze_in_context(project.root_path, opts, embeddings);
        if (!analysis) return Unexpected{ProjectError{analysis.error().message}};
        Context context = std::make_shared<core::AnalysisContext>(std::move(*analysis));
        if (core::is_partial_scope(context->partial)) return context;
        const auto saved = results.put(id, stamp, context);
        if (!saved) return Unexpected{saved.error()};

        // Stability is a local observation. A broken state file must not undo the snapshot.
        const auto links =
            context->links ? std::span<const Link>(*context->links) : std::span<const Link>{};
        const auto recorded = spec::record_analysis(project.root_path, links, stamp);
        if (!recorded)
            obs::vg_write("warn", "link stability record failed",
                          {{"project", id}, {"error", recorded.error().message}});
        return context;
    }

    ProjectResult<SummaryCounts> fresh_summary(const Project& project) {
        const auto stamp = fingerprint(project);
        if (!stamp) return Unexpected{stamp.error()};
        if (auto hit = results.get_if_fresh(project.id, *stamp)) return summarize(*hit);
        const auto disk = results.read_snapshot(project.id);
        if (disk && disk->fingerprint == *stamp) return disk->counts;
        const auto context = run(project, *stamp, {});
        if (!context) return Unexpected{context.error()};
        return summarize(**context);
    }
};

void refresh(const std::shared_ptr<Session>& session, const Project& project) {
    try {
        const auto result = session->fresh_summary(project);
        if (!result)
            obs::vg_write("warn", "project summary revalidate failed",
                          {{"project", project.id}, {"error", result.error().message}});
    } catch (const std::exception& error) {
        obs::vg_write("warn", "project summary revalidate failed",
                      {{"project", project.id}, {"error", error.what()}});
    }
}
} // namespace

struct ProjectManager::State {
    ProjectRegistry projects;
    std::map<std::string, SpecConfigStatus> status;
    std::shared_ptr<Session> session;
    // The future is destroyed first, joining its task before releasing the session.
    std::future<void> refresh_job;

    State(ProjectRegistry registry, ProjectManagerOptions options)
        : projects(std::move(registry)), session(std::make_shared<Session>(std::move(options))) {}

    Session& active() {
        if (refresh_job.valid()) refresh_job.get();
        return *session;
    }

    void revalidate(const Project& project) {
        try {
            refresh_job = std::async(std::launch::async, refresh, session, project);
        } catch (const std::system_error& error) {
            obs::vg_write("warn", "project summary revalidate failed",
                          {{"project", project.id}, {"error", error.what()}});
        }
    }
};

ProjectManager::ProjectManager(ProjectManagerOptions options)
    : ProjectManager(ProjectRegistry{}, std::move(options)) {}
ProjectManager::ProjectManager(ProjectRegistry registry, ProjectManagerOptions options)
    : state_(std::make_unique<State>(std::move(registry), std::move(options))) {}
ProjectManager::~ProjectManager() noexcept = default;
ProjectManager::ProjectManager(ProjectManager&&) noexcept = default;
ProjectManager& ProjectManager::operator=(ProjectManager&& other) noexcept = default;

ProjectResult<ProjectManager> ProjectManager::load(ProjectManagerOptions options) {
    auto projects = load_registry(options.home_dir);
    if (!projects) return Unexpected{projects.error()};
    return ProjectManager(std::move(*projects), std::move(options));
}

ProjectResult<std::string> ProjectManager::save() const {
    return save_registry(state_->projects, state_->active().options.home_dir);
}
ProjectRegistry& ProjectManager::registry() & { return state_->projects; }
AnalysisCache& ProjectManager::cache() & { return state_->active().results; }
std::vector<Project> ProjectManager::list() const { return state_->projects.list(); }
std::optional<Project> ProjectManager::get(std::string_view id) const {
    return state_->projects.get(id);
}
std::optional<std::string> ProjectManager::selected() const { return state_->projects.selected(); }
ProjectResult<std::monostate> ProjectManager::select(std::string_view id) {
    return state_->projects.select(id);
}

std::optional<std::string> ProjectManager::effective_ontology_dir(const Project& project) {
    return state_->active().resolver.ontology_dir(project);
}

ProjectResult<std::string> ProjectManager::resolve_id(Id id) const {
    const auto target = id ? std::string{*id} : selected().value_or("");
    if (target.empty())
        return Unexpected{ProjectError{"ProjectManager: no project specified and none selected"}};
    if (!get(target))
        return Unexpected{ProjectError{"ProjectManager: unknown project \"" + target + "\""}};
    return target;
}

ProjectResult<Project> ProjectManager::add_project(const ProjectInput& input) {
    const auto checked =
        detail::validate_root(input.root_path, input.knowledge_write_root, input.spec_dirs);
    if (!checked) return Unexpected{checked.error()};
    auto added = registry().add(input);
    if (!added) return Unexpected{added.error()};
    state_->status.erase(added->id);
    const auto result = save();
    if (!result) return Unexpected{result.error()};
    return added;
}

ProjectResult<bool> ProjectManager::remove_project(std::string_view id) {
    if (!registry().remove(id)) return false;
    cache().invalidate(std::string{id});
    state_->status.erase(std::string{id});
    const auto result = save();
    if (!result) return Unexpected{result.error()};
    return true;
}

ProjectResult<Project> ProjectManager::update_spec_dirs(
    std::string_view id, const std::optional<std::vector<std::string>>& dirs) {
    const auto resolved = resolve_id(id);
    if (!resolved) return Unexpected{resolved.error()};
    if (dirs)
        for (const auto& dir : *dirs)
            if (!detail::directory(dir))
                return Unexpected{
                    ProjectError{"spec dir does not exist or is not a directory: " + dir}};
    auto project = *get(*resolved);
    project.spec_dirs = dirs;
    project.spec_dirs_auto.reset();
    auto updated = registry().update(project);
    state_->status.erase(*resolved);
    const auto result = save();
    if (!result) return Unexpected{result.error()};
    return std::move(*updated);
}

ProjectResult<Project> ProjectManager::update_knowledge_write_root(
    std::string_view id, const std::optional<std::string>& root) {
    const auto resolved = resolve_id(id);
    if (!resolved) return Unexpected{resolved.error()};
    auto project = *get(*resolved);
    const auto checked = detail::validate_root(project.root_path, root, project.spec_dirs);
    if (!checked) return Unexpected{checked.error()};
    project.knowledge_write_root = root;
    auto updated = registry().update(project);
    cache().invalidate(*resolved);
    const auto result = save();
    if (!result) return Unexpected{result.error()};
    return std::move(*updated);
}

ProjectResult<SpecConfigStatus> ProjectManager::ensure_spec_config(Id id) {
    auto resolved = resolve_id(id);
    if (!resolved) return Unexpected{resolved.error()};
    auto found = state_->status.find(*resolved);
    if (found != state_->status.end()) return found->second;
    auto project = *get(*resolved);
    auto status = state_->active().resolver.discover(project);
    if (status.source == SpecConfigStatus::Source::Auto && project.spec_dirs != status.dirs) {
        project.spec_dirs = status.dirs;
        project.spec_dirs_auto = true;
        if (!registry().update(project))
            return Unexpected{ProjectError{"ProjectManager: project removed"}};
        const auto saved = save();
        if (!saved) return Unexpected{saved.error()};
    }
    state_->status.emplace(*resolved, status);
    return status;
}

ProjectResult<std::string> ProjectManager::fingerprint(Id id) {
    auto resolved = resolve_id(id);
    if (!resolved) return Unexpected{resolved.error()};
    return state_->active().fingerprint(*get(*resolved));
}

ProjectResult<Context> ProjectManager::analyze_project(Id id, const Scope& scope) {
    const auto resolved = resolve_id(id);
    if (!resolved) return Unexpected{resolved.error()};
    const auto config = ensure_spec_config(*resolved);
    if (!config) return Unexpected{config.error()};
    const auto project = *get(*resolved);
    auto& session = state_->active();
    const auto stamp = session.fingerprint(project);
    if (!stamp) return Unexpected{stamp.error()};
    return session.run(project, *stamp, scope);
}

ProjectResult<Context> ProjectManager::get_context(Id id) { return analyze_project(id); }

ProjectResult<SummaryCounts> ProjectManager::summary(Id id, bool stale) {
    const auto resolved = resolve_id(id);
    if (!resolved) return Unexpected{resolved.error()};
    const auto project = *get(*resolved);
    auto& session = state_->active();
    if (stale) {
        if (auto snap = session.results.read_snapshot(*resolved)) {
            state_->revalidate(project);
            return std::move(snap->counts);
        }
    }
    return session.fresh_summary(project);
}

ProjectResult<Json> ProjectManager::cached_artifact(Id id, std::string_view name,
                                                    const ArtifactBuilder& build) {
    const auto resolved = resolve_id(id);
    if (!resolved) return Unexpected{resolved.error()};
    const auto config = ensure_spec_config(*resolved);
    if (!config) return Unexpected{config.error()};
    const auto project = *get(*resolved);
    auto& session = state_->active();
    const auto stamp = session.fingerprint(project);
    if (!stamp) return Unexpected{stamp.error()};
    return session.results.artifact(*resolved, name, *stamp, [&]() -> ProjectResult<Json> {
        const auto context = session.run(project, *stamp, {});
        if (!context) return Unexpected{context.error()};
        return build(**context);
    });
}
} // namespace anatomia::project
