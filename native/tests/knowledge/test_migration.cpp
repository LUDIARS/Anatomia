#include "derive_cases.hpp"
#include "integral/scene.hpp"
#include "knowledge/migration/apply.hpp"
#include "knowledge/migration/inventory.hpp"
#include "knowledge/migration/plan.hpp"
#include "knowledge/scene/project_reader.hpp"

namespace anatomia::knowledge {
namespace {
struct Migration {
    cases::Directory dir;
    project::Project project = cases::demo_project(dir);
    Json row = cases::derive_fixture().at("migration");
    std::optional<SceneManifest> manifest{std::in_place};
    SceneKnowledgePaths paths = scene_knowledge_paths(project).value();

    Migration() {
        project.name = "local";
        for (const auto& [path, value] : row.at("inputs").items())
            lapilli::fs::write_file(dir.scratch_path() / lapilli::fs::from_utf8(path),
                                    value.get<std::string>());
        CanonicalScene scene;
        scene.id = "scene:demo/item";
        scene.aliases = {"old"};
        scene.label = "Item";
        manifest->scenes.push_back(scene);
    }
    KnowledgeResult<LegacyMigrationPlan> preview(
        const KnowledgeGraph& state = KnowledgeGraph{}) const {
        return plan_legacy_knowledge_migration({project, state, manifest, {}, paths.write_root});
    }
    KnowledgeResult<LegacyMigrationApplyResult> apply(
        const LegacyMigrationApplyRequest& request) const {
        return apply_legacy_knowledge_migration(
            {project, request, paths.knowledge_log_path, manifest, {}, paths.write_root});
    }
};
constexpr auto kMigrate =
    "preview, apply and re-inventory retained legacy artifacts against the Node reference";
LAPILLI_TEST(kMigrate) {
    Migration test;
    const auto& expected = test.row.at("plan");
    const auto plan = test.preview().value();
    LAPILLI_CHECK(plan.can_apply && plan.conflicts.empty());
    LAPILLI_CHECK_EQ(plan.inventory.size(), 5U);
    LAPILLI_CHECK_EQ(plan.source_fingerprint, cases::field(expected, "sourceFingerprint"));
    LAPILLI_CHECK(plan.warnings == expected.at("warnings").get<std::vector<std::string>>());
    const auto& note = expected.at("annotationWrites").at(0);
    LAPILLI_CHECK_EQ(plan.annotation_writes.at(0).content, cases::field(note, "content"));
    const auto log = lapilli::fs::from_utf8(test.paths.knowledge_log_path);
    LAPILLI_CHECK(!std::filesystem::exists(log));
    LegacyMigrationApplyRequest request{false, plan.source_fingerprint, {}};
    LAPILLI_CHECK(!test.apply(request));
    request.confirm_apply = true;
    const auto result = test.apply(request).value();
    LAPILLI_CHECK_EQ(result.annotation_paths.at(0), cases::field(note, "path"));
    const auto target = lapilli::fs::from_utf8(test.paths.write_root) /
                        lapilli::fs::from_utf8(result.annotation_paths.at(0));
    LAPILLI_CHECK_EQ(cases::read_bytes(target), cases::field(note, "content"));
    const auto bytes = cases::read_bytes(log);
    LAPILLI_CHECK_EQ(bytes, cases::field(test.row, "bytes"));
    const auto next = test.preview(replay_knowledge_log(bytes).value()).value();
    LAPILLI_CHECK(next.can_apply && next.annotation_writes.empty() &&
                  next.transaction_draft.operations.empty());
    LAPILLI_CHECK_EQ(next.transaction_draft.transaction_id,
                     cases::field(test.row.at("next").at("transactionDraft"), "transactionId"));
    const auto conflict = test.apply(request);
    LAPILLI_CHECK(!conflict);
    LAPILLI_CHECK_EQ(conflict.error().message, cases::field(test.row, "conflict"));
    for (const auto& [path, value] : test.row.at("inputs").items())
        LAPILLI_CHECK_EQ(cases::read_bytes(test.dir.scratch_path() / lapilli::fs::from_utf8(path)),
                         value.get<std::string>());
}
constexpr auto kMigrationGuard =
    "block changed input and inventory malformed documents without executing legacy definitions";
LAPILLI_TEST(kMigrationGuard) {
    Migration test;
    const auto plan = test.preview().value();
    const auto source = test.dir.scratch_path() / ".anatomia/domains";
    lapilli::fs::write_file(source / "one.json", "[]");
    const auto stale = test.apply({true, plan.source_fingerprint, {}});
    LAPILLI_CHECK(!stale && stale.error().code == KnowledgeError::StaleRevision);
    lapilli::fs::write_file(source / "one.json", "{}");
    lapilli::fs::write_file(source / "legacy.mjs", "// data only\n");
    lapilli::fs::write_file(test.dir.scratch_path() / "spec/data/local.taxonomy.json", "[]");
    test.manifest.reset();
    const auto invalid = test.preview().value();
    LAPILLI_CHECK(!invalid.can_apply);
    LAPILLI_CHECK_EQ(invalid.conflicts.size(), 4U);
    LAPILLI_CHECK(!test.apply({true, invalid.source_fingerprint, {}}));
    LAPILLI_CHECK(!std::filesystem::exists(lapilli::fs::from_utf8(test.paths.knowledge_log_path)));
    test.project.name = "../outside";
    LAPILLI_CHECK(!inventory_legacy_knowledge(test.project));
}
} // namespace
} // namespace anatomia::knowledge
