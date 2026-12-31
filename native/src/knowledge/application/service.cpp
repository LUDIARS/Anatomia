#include "knowledge/application/service.hpp"

#include "knowledge/migration/apply.hpp"
#include "knowledge/migration/plan.hpp"
#include "knowledge/scene/project_reader.hpp"
#include "project/types.hpp"

namespace anatomia::knowledge {
namespace {
using Service = KnowledgeApplicationService;
struct SavedScenes {
    std::optional<SceneManifest> manifest;
    std::vector<std::string> reasons;
};
KnowledgeResult<SavedScenes> load_scenes(const SceneKnowledgeApplication& scenes) {
    auto read = scenes.query();
    if (read) return SavedScenes{std::move(read->manifest), std::move(read->stale_reasons)};
    if (read.error().code == KnowledgeError::Missing) return SavedScenes{{}, {"manifest-missing"}};
    return Unexpected{read.error()};
}
} // namespace
KnowledgeApplicationService::KnowledgeApplicationService(KnowledgeProjectPort port,
                                                         DomainKnowledgeApplication domains)
    : port_(std::move(port)),
      domains_(std::move(domains)),
      scenes_(port_, domains_),
      entrypoints_(port_, domains_) {}
KnowledgeResult<Service> Service::create(KnowledgeProjectPort port) {
    auto domains = DomainKnowledgeApplication::create(port);
    if (!domains) return Unexpected{domains.error()};
    return Service{std::move(port), std::move(*domains)};
}
DomainKnowledgeApplication& Service::domains() & noexcept { return domains_; }
SceneKnowledgeApplication& Service::scenes() & noexcept { return scenes_; }
EntryPointKnowledgeApplication& Service::entrypoints() & noexcept { return entrypoints_; }
KnowledgeResult<KnowledgeStatusReport> Service::status() const {
    const auto state = domains_.state();
    if (!state) return Unexpected{state.error()};
    const auto saved = load_scenes(scenes_);
    if (!saved) return Unexpected{saved.error()};
    using State = KnowledgeStatusReport::SceneProjectionState;
    KnowledgeStatusReport report{port_.project->id, state->head,   {}, true,
                                 State::Missing,    saved->reasons};
    if (saved->manifest) {
        report.source_revision = saved->manifest->source_revision;
        report.rebuild_required = !saved->reasons.empty();
        report.scene_projection = report.rebuild_required ? State::Stale : State::Current;
    }
    return report;
}
KnowledgeResult<LegacyMigrationPlan> Service::plan_legacy_migration() const {
    const auto paths = scene_knowledge_paths(*port_.project);
    if (!paths) return Unexpected{paths.error()};
    const auto saved = load_scenes(scenes_);
    if (!saved) return Unexpected{saved.error()};
    const auto state = domains_.state();
    if (!state) return Unexpected{state.error()};
    return plan_legacy_knowledge_migration(
        {*port_.project, *state, saved->manifest, saved->reasons, paths->write_root});
}
KnowledgeResult<LegacyMigrationApplyResult> Service::apply_legacy_migration(
    const LegacyMigrationApplyRequest& request) {
    const auto paths = scene_knowledge_paths(*port_.project);
    if (!paths) return Unexpected{paths.error()};
    const auto saved = load_scenes(scenes_);
    if (!saved) return Unexpected{saved.error()};
    return apply_legacy_knowledge_migration({*port_.project, request, domains_.knowledge_log_path(),
                                             saved->manifest, saved->reasons, paths->write_root});
}
} // namespace anatomia::knowledge
