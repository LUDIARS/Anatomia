#include "knowledge/application/domain_application.hpp"
#include "knowledge/application/entrypoint_application.hpp"
#include "knowledge/application/manager_port.hpp"
#include "knowledge/application/port.hpp"
#include "knowledge/application/scene_application.hpp"
#include "knowledge/application/service.hpp"
#include "knowledge/artifact_writer.hpp"
#include "knowledge/canonical_json.hpp"
#include "knowledge/code_symbol.hpp"
#include "knowledge/domain/assignments.hpp"
#include "knowledge/domain/domain_okf.hpp"
#include "knowledge/domain/drift.hpp"
#include "knowledge/domain/gate_a.hpp"
#include "knowledge/domain/gate_b.hpp"
#include "knowledge/domain/gate_c.hpp"
#include "knowledge/domain/hierarchy.hpp"
#include "knowledge/domain/organization_view.hpp"
#include "knowledge/domain/relation_types.hpp"
#include "knowledge/domain/review_notes.hpp"
#include "knowledge/domain/spec_proposals.hpp"
#include "knowledge/domain/types.hpp"
#include "knowledge/domain/ux_critical.hpp"
#include "knowledge/domain_correspondence/derive.hpp"
#include "knowledge/domain_correspondence/types.hpp"
#include "knowledge/entrypoint/derive.hpp"
#include "knowledge/entrypoint/project_reader.hpp"
#include "knowledge/entrypoint/projection.hpp"
#include "knowledge/entrypoint/sync.hpp"
#include "knowledge/entrypoint/types.hpp"
#include "knowledge/error.hpp"
#include "knowledge/log.hpp"
#include "knowledge/migration/apply.hpp"
#include "knowledge/migration/inventory.hpp"
#include "knowledge/migration/plan.hpp"
#include "knowledge/migration/types.hpp"
#include "knowledge/refactoring_tasks.hpp"
#include "knowledge/scene/derive.hpp"
#include "knowledge/scene/inventory.hpp"
#include "knowledge/scene/project_reader.hpp"
#include "knowledge/scene/projection.hpp"
#include "knowledge/scene/reader.hpp"
#include "knowledge/scene/sync.hpp"
#include "knowledge/scene/types.hpp"
#include "knowledge/types.hpp"

#include <lapilli/test/check.hpp>

#include <concepts>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>

namespace anatomia::knowledge {

static_assert(std::same_as<decltype(replay_knowledge_log("")), KnowledgeResult<KnowledgeGraph>>);
static_assert(noexcept(replay_knowledge_log("")));
static_assert(noexcept(read_scene_manifest("")));
static_assert(noexcept(read_scene_annotations("")));
static_assert(noexcept(validate_scene_annotation(std::declval<const SceneAnnotation&>())));
static_assert(noexcept(validate_scene_annotation(std::declval<const Json&>())));
static_assert(std::same_as<decltype(read_scene_manifest), ReadSceneManifest>);
static_assert(std::same_as<decltype(read_scene_annotations), ReadSceneAnnotations>);
static_assert(std::same_as<decltype(entry_point_knowledge_paths), ResolveEntryPointKnowledgePaths>);
static_assert(std::same_as<decltype(scene_knowledge_paths), ResolveSceneKnowledgePaths>);
static_assert(
    std::same_as<decltype(compute_entry_point_source_revision), ComputeEntryPointSourceRevision>);
static_assert(std::same_as<decltype(compute_scene_source_revision), ComputeSceneSourceRevision>);
static_assert(
    std::same_as<decltype(read_project_entry_point_inspection), ReadProjectEntryPointInspection>);
static_assert(std::same_as<decltype(read_project_scene_inspection), ReadProjectSceneInspection>);
static_assert(
    std::same_as<decltype(EntryPointInspection::manifest), std::optional<EntryPointGraphManifest>>);
static_assert(
    std::same_as<decltype(EntryPointInspection::knowledge_head), std::optional<std::string>>);
static_assert(std::same_as<decltype(SceneManifestExpectation::knowledge_head),
                           OptionalNullable<std::string>>);
// Check the function type at G1. Batch 3 also checks the actual one-argument call with defaults.
static_assert(std::is_nothrow_default_constructible_v<SceneManifestExpectation>);
static_assert(noexcept(std::declval<ReadSceneManifest&>()("", SceneManifestExpectation{}, {}, {})));
static_assert(std::same_as<ReadSceneManifest, KnowledgeResult<SceneInspection>(
                                                  std::string_view, const SceneManifestExpectation&,
                                                  std::span<const SceneAnnotation>,
                                                  std::span<const SceneObservation>) noexcept>);
static_assert(std::same_as<ReadSceneAnnotations, KnowledgeResult<std::vector<SceneAnnotation>>(
                                                     std::string_view) noexcept>);
static_assert(std::same_as<ValidateSceneAnnotationJson,
                           KnowledgeResult<SceneAnnotation>(const Json&) noexcept>);
static_assert(std::same_as<ValidateSceneAnnotation,
                           KnowledgeResult<SceneAnnotation>(const SceneAnnotation&) noexcept>);
static_assert(std::same_as<ResolveEntryPointKnowledgePaths,
                           KnowledgeResult<EntryPointKnowledgePaths>(const project::Project&)>);
static_assert(std::same_as<ResolveSceneKnowledgePaths,
                           KnowledgeResult<SceneKnowledgePaths>(const project::Project&)>);
static_assert(std::same_as<ComputeEntryPointSourceRevision,
                           KnowledgeResult<std::string>(const project::Project&) noexcept>);
static_assert(std::same_as<ComputeSceneSourceRevision,
                           KnowledgeResult<std::string>(const project::Project&) noexcept>);
static_assert(std::same_as<ReadProjectEntryPointInspection, KnowledgeResult<EntryPointInspection>(
                                                                const project::Project&) noexcept>);
static_assert(std::same_as<ReadProjectSceneInspection,
                           KnowledgeResult<SceneInspection>(const project::Project&) noexcept>);
static_assert(std::same_as<decltype(std::declval<const SceneKnowledgeApplication&>().query()),
                           KnowledgeResult<SceneInspection>>);
static_assert(std::same_as<decltype(std::declval<const EntryPointKnowledgeApplication&>().query()),
                           KnowledgeResult<EntryPointInspection>>);
static_assert(std::same_as<decltype(std::declval<const KnowledgeApplicationService&>().status()),
                           KnowledgeResult<KnowledgeStatusReport>>);
static_assert(std::same_as<decltype(std::declval<const DomainKnowledgeApplication&>().query()),
                           KnowledgeResult<DomainOrganizationView>>);
static_assert(!std::is_convertible_v<GateAApproval, GateARequest>);
static_assert(!std::is_convertible_v<LegacyMigrationPlan, LegacyMigrationApplyRequest>);

constexpr auto kExpectedHead =
    "absence, explicit empty log and a specific expected head are distinct";
LAPILLI_TEST(kExpectedHead) {
    SceneManifestExpectation expectation;
    LAPILLI_CHECK(std::holds_alternative<std::monostate>(expectation.knowledge_head));
    expectation.knowledge_head = nullptr;
    LAPILLI_CHECK(std::holds_alternative<std::nullptr_t>(expectation.knowledge_head));
    expectation.knowledge_head = std::string{"sha256:head"};
    LAPILLI_CHECK_EQ(std::get<std::string>(expectation.knowledge_head), "sha256:head");
}

constexpr auto kDerivedSetCopy = "a derived set is one operation and survives transaction copies";
LAPILLI_TEST(kDerivedSetCopy) {
    KnowledgeTransactionDraft draft;
    auto& operations = draft.operations;
    operations.emplace_back(RemoveEdge{"previous"});
    auto& replacement = std::get<ReplaceDerivedSet>(operations.emplace_back(ReplaceDerivedSet{}));
    replacement.owner = "scene-definition:fixture";
    replacement.nodes.emplace_back().id = "scene:fixture";
    replacement.edges.emplace_back().id = "scene-has-entry:fixture";
    const auto copy = draft;
    operations.clear();
    LAPILLI_CHECK_EQ(copy.operations.size(), 2U);
    LAPILLI_CHECK_EQ(std::get<RemoveEdge>(copy.operations.front()).id, "previous");
    const auto& saved = std::get<ReplaceDerivedSet>(copy.operations.back());
    LAPILLI_CHECK_EQ(saved.owner, "scene-definition:fixture");
    LAPILLI_CHECK_EQ(saved.nodes.front().id, "scene:fixture");
    LAPILLI_CHECK_EQ(saved.edges.front().id, "scene-has-entry:fixture");
}

constexpr auto kExplicitApproval = "gate and migration approvals require an explicit confirmation";
LAPILLI_TEST(kExplicitApproval) {
    LAPILLI_CHECK(!GateAApproval{}.confirm_apply);
    LAPILLI_CHECK(!GateBApproval{}.confirm_apply);
    LAPILLI_CHECK(!GateCApproval{}.confirm_apply);
    LAPILLI_CHECK(!LegacyMigrationApplyRequest{}.confirm_apply);
    LAPILLI_CHECK(!SceneSyncApproval{}.confirm_sync);
}

constexpr auto kCommittedSync =
    "a committed sync may carry a projection error without losing its head";
LAPILLI_TEST(kCommittedSync) {
    SceneSyncResult sync;
    sync.knowledge_head = "sha256:committed";
    sync.projections_stale = true;
    sync.projection_error = "write failed";
    const KnowledgeResult<SceneSyncResult> result{sync};
    LAPILLI_CHECK(result.has_value());
    LAPILLI_CHECK(result->projections_stale);
    LAPILLI_CHECK(!result->projection.has_value());
    LAPILLI_CHECK_EQ(result->knowledge_head, "sha256:committed");
    LAPILLI_CHECK_EQ(*result->projection_error, "write failed");
}

} // namespace anatomia::knowledge
