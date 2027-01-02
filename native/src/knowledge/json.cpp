// @implements SPEC-knowledge-adapter-migration
#include "knowledge/json.hpp"

#include "knowledge/canonical_json.hpp"
#include "knowledge/domain/gates.hpp"
#include "knowledge/log_record.hpp"
#include "knowledge/manifest.hpp"

#include <array>
#include <stdexcept>

namespace anatomia::knowledge {
namespace {
using Strings = std::vector<std::string>;

Json nullable(const std::optional<std::string>& value) {
    return value ? Json(*value) : Json(nullptr);
}

template <std::size_t N, class T>
Json name(const std::array<std::string_view, N>& names, T value) {
    return names.at(static_cast<std::size_t>(value));
}

template <class T>
Json rows(const std::vector<T>& values) {
    auto result = Json::array();
    for (const auto& value : values) result.push_back(encode(value));
    return result;
}

// The key order that JSON.parse finds in a canonical file.
Json saved(const Json& value) {
    const auto bytes = canonical_json(value);
    if (!bytes) throw std::invalid_argument(bytes.error().message);
    return lapilli::json::parse(*bytes);
}

Json annotation_json(const SceneAnnotation& annotation) {
    Json row = {{"sceneId", annotation.scene_id}};
    if (annotation.label) row["label"] = *annotation.label;
    if (annotation.description) row["description"] = *annotation.description;
    if (annotation.review_note) row["reviewNote"] = *annotation.review_note;
    return row;
}

Json observation_json(const SceneObservation& item) {
    const auto frames =
        item.frame_range ? Json{{"start", item.frame_range->start}, {"end", item.frame_range->end}}
                         : Json(nullptr);
    return {{"observationId", item.observation_id},
            {"traceRevision", item.trace_revision},
            {"sceneId", nullable(item.scene_id)},
            {"observedAnchorIds", item.observed_anchor_ids},
            {"frameRange", frames},
            {"confidence", item.confidence},
            {"provisionalDiagnostic", nullable(item.provisional_diagnostic)}};
}

Json manifest_json(const GeneratedManifest& manifest) {
    auto files = Json::array();
    for (const auto& file : manifest.files)
        files.push_back({{"path", file.path},
                         {"contentHash", file.content_hash},
                         {"entityId", file.entity_id}});
    return {{"schemaVersion", GeneratedManifest::kSchemaVersion},
            {"generatorSchema", manifest.generator_schema},
            {"projectionSchema", manifest.projection_schema},
            {"knowledgeHead", nullable(manifest.knowledge_head)},
            {"sourceRevision", manifest.source_revision},
            {"sourceFingerprint", manifest.source_fingerprint},
            {"outputFingerprint", manifest.output_fingerprint},
            {"files", std::move(files)}};
}

Json symbol_json(const CodeSymbolEvidence& symbol) {
    return {{"symbolId", symbol.symbol_id},
            {"language", symbol.language},
            {"qualifiedName", symbol.qualified_name},
            {"sourcePath", symbol.source_path},
            {"startLine", symbol.start_line},
            {"endLine", symbol.end_line},
            {"signature", symbol.signature},
            {"signatureShape", symbol.signature_shape},
            {"sourceRevision", symbol.source_revision},
            {"contentFingerprint", symbol.content_fingerprint}};
}

Json finding_json(const DomainDriftFinding& finding) {
    static constexpr auto kKinds = std::to_array<std::string_view>(
        {"aligned", "spec-only", "code-only", "wrong-membership", "overlap", "boundary-drift",
         "stale-spec-link", "contradiction", "hierarchy-invalid"});
    static constexpr auto kGates =
        std::to_array<std::string_view>({"gate-a", "gate-b", "gate-c", "none"});
    return {
        {"kind", name(kKinds, finding.kind)}, {"domainIds", finding.domain_ids},
        {"symbolIds", finding.symbol_ids},    {"clauseIds", finding.clause_ids},
        {"evidence", finding.evidence},       {"disposition", name(kGates, finding.disposition)}};
}

// Append { ...context } at the current position of an object literal.
void spread(Json& row, const SemanticProposalContext& context) {
    row["sourceRevision"] = context.source_revision;
    row["analysisSnapshotId"] = context.analysis_snapshot_id;
    row["expectedHead"] = nullable(context.expected_head);
}

Json semantic_json(const SemanticDomainProposal& proposal) {
    static constexpr auto kKinds =
        std::to_array<std::string_view>({"split", "merge", "boundary", "hierarchy"});
    return {{"proposalId", proposal.proposal_id},
            {"kind", name(kKinds, proposal.kind)},
            {"affectedDomainIds", proposal.affected_domain_ids},
            {"affectedSymbolIds", proposal.affected_symbol_ids},
            {"affectedClauseIds", proposal.affected_clause_ids},
            {"evidence", proposal.evidence},
            {"unresolvedQuestions", proposal.unresolved_questions},
            {"sourceRevision", proposal.source_revision},
            {"analysisSnapshotId", proposal.analysis_snapshot_id},
            {"expectedHead", nullable(proposal.expected_head)},
            {"requiresGate", SemanticDomainProposal::kRequiresGate}};
}

Json note_json(const DomainReviewNoteProposal& proposal) {
    static constexpr auto kKinds =
        std::to_array<std::string_view>({"description", "assignment", "other"});
    auto human = Json::array();
    for (const auto& item : proposal.evidence.human)
        human.push_back({{"field", DomainReviewNoteProposal::HumanNote::kField},
                         {"value", item.value},
                         {"reviewRef", item.review_ref}});
    Json row = {{"proposalId", proposal.proposal_id},
                {"kind", DomainReviewNoteProposal::kKind},
                {"noteKind", name(kKinds, proposal.note_kind)},
                {"affectedDomainIds", proposal.affected_domain_ids},
                {"note", proposal.note},
                {"reviewRef", proposal.review_ref},
                {"evidence", {{"human", std::move(human)}}},
                {"unresolvedQuestions", proposal.unresolved_questions}};
    spread(row, proposal);
    row["requiresGate"] = DomainReviewNoteProposal::kRequiresGate;
    return row;
}

Json domain_json(const DomainOrganizationView::Domain& domain) {
    using Status = DomainOrganizationView::Domain::ImplementationStatus;
    return {{"id", domain.id},
            {"name", domain.name},
            {"purpose", domain.purpose},
            {"assignable", domain.assignable},
            {"parentId", nullable(domain.parent_id)},
            {"childIds", domain.child_ids},
            {"ownedClauseIds", domain.owned_clause_ids},
            {"ownedCodeSymbolIds", domain.owned_code_symbol_ids},
            {"implementationStatus",
             domain.implementation_status == Status::Implemented ? "implemented" : "missing"}};
}

Json unassigned_json(const DomainOrganizationView::UnassignedSymbol& symbol) {
    Json row = {{"id", symbol.id},
                {"anchorId", nullable(symbol.anchor_id)},
                {"qualifiedName", symbol.qualified_name},
                {"sourcePath", symbol.source_path}};
    if (const auto& range = symbol.source_range) {
        // A logged range comes from the canonical log, where endLine sorts first.
        Json lines = symbol.anchor_id
                         ? Json{{"startLine", range->start_line}, {"endLine", range->end_line}}
                         : Json{{"endLine", range->end_line}, {"startLine", range->start_line}};
        row["sourceRange"] = std::move(lines);
    }
    return row;
}
} // namespace

Json encode(const KnowledgeStatusReport& status) {
    static constexpr auto kStates =
        std::to_array<std::string_view>({"current", "stale", "missing"});
    return {{"projectId", status.project_id},
            {"knowledgeHead", nullable(status.knowledge_head)},
            {"sourceRevision", nullable(status.source_revision)},
            {"rebuildRequired", status.rebuild_required},
            {"sceneProjection", name(kStates, status.scene_projection)},
            {"staleReasons", status.stale_reasons}};
}

Json encode(const KnowledgeTransactionDraft& draft) { return detail::draft_record(draft); }

Json encode(const KnowledgeTransaction& transaction) {
    return detail::transaction_record(transaction);
}

Json encode(const SceneInspection& inspection) {
    const auto manifest = saved(detail::scene_manifest_json(inspection.manifest));
    auto scenes = Json::array();
    for (const auto& scene : inspection.scenes) {
        auto row = saved(detail::scene_json(scene));
        row["annotation"] = scene.annotation ? annotation_json(*scene.annotation) : Json(nullptr);
        scenes.push_back(std::move(row));
    }
    auto observations = Json::array();
    for (const auto& item : inspection.observations) observations.push_back(observation_json(item));
    return {{"manifest", manifest},
            {"scenes", std::move(scenes)},
            {"observations", std::move(observations)},
            {"stale", inspection.stale},
            {"staleReasons", inspection.stale_reasons}};
}

Json encode(const GeneratedWriteResult& result) {
    return {{"manifest", manifest_json(result.manifest)},
            {"written", result.written},
            {"unchanged", result.unchanged},
            {"removed", result.removed}};
}

Json encode(const SceneSyncResult& result) {
    return {{"transaction", result.transaction ? encode(*result.transaction) : Json(nullptr)},
            {"knowledgeHead", result.knowledge_head},
            {"canonicalChanged", result.canonical_changed},
            {"manifest", detail::scene_manifest_json(result.manifest)},
            {"canonicalCommitted", SceneSyncResult::kCanonicalCommitted},
            {"projectionsStale", result.projections_stale},
            {"projection", result.projection ? encode(*result.projection) : Json(nullptr)},
            {"projectionError", nullable(result.projection_error)}};
}

Json encode(const LegacyMigrationPlan& plan) {
    static constexpr auto kArtifacts = std::to_array<std::string_view>(
        {"editable-domain", "domain-def", "taxonomy", "screens", "manual-scenes"});
    static constexpr auto kConflicts = std::to_array<std::string_view>(
        {"duplicate-domain", "invalid-artifact", "unmatched-manual-scene", "annotation-collision",
         "stale-scene-manifest"});
    auto inventory = Json::array();
    for (const auto& item : plan.inventory)
        inventory.push_back({{"kind", name(kArtifacts, item.kind)},
                             {"path", item.path},
                             {"exists", item.exists},
                             {"recordCount", item.record_count},
                             {"contentHash", nullable(item.content_hash)}});
    auto writes = Json::array();
    for (const auto& item : plan.annotation_writes)
        writes.push_back(
            {{"sceneId", item.scene_id}, {"path", item.path}, {"content", item.content}});
    auto conflicts = Json::array();
    for (const auto& item : plan.conflicts)
        conflicts.push_back(
            {{"code", name(kConflicts, item.code)}, {"path", item.path}, {"detail", item.detail}});
    return {{"schemaVersion", LegacyMigrationPlan::kSchemaVersion},
            {"projectId", plan.project_id},
            {"expectedHead", nullable(plan.expected_head)},
            {"sourceFingerprint", plan.source_fingerprint},
            {"inventory", std::move(inventory)},
            {"transactionDraft", encode(plan.transaction_draft)},
            {"annotationWrites", std::move(writes)},
            {"conflicts", std::move(conflicts)},
            {"warnings", plan.warnings},
            {"canApply", plan.can_apply},
            {"originalsRetained", LegacyMigrationPlan::kOriginalsRetained}};
}

Json encode(const LegacyMigrationApplyResult& result) {
    return {{"transaction", encode(result.transaction)},
            {"annotationPaths", result.annotation_paths},
            {"originalsRetained", LegacyMigrationApplyResult::kOriginalsRetained}};
}

Json encode(const DomainOrganizationView& view) {
    using Finding = DomainOrganizationView::Finding;
    static constexpr auto kDispositions =
        std::to_array<std::string_view>({"none", "gate-a", "gate-b"});
    auto domains = Json::array();
    for (const auto& domain : view.domains) domains.push_back(domain_json(domain));
    auto edges = Json::array();
    for (const auto& edge : view.typed_edges)
        edges.push_back({{"id", edge.id},
                         {"kind", edge.kind},
                         {"from", edge.from},
                         {"to", edge.to},
                         {"evidence", edge.evidence ? *edge.evidence : Json(nullptr)}});
    auto symbols = Json::array();
    for (const auto& symbol : view.unassigned_code_symbols)
        symbols.push_back(unassigned_json(symbol));
    auto findings = Json::array();
    for (const auto& item : view.drift_findings)
        findings.push_back(
            {{"kind", item.kind == Finding::Kind::SpecOnly ? "spec-only" : "code-only"},
             {"entityId", item.entity_id},
             {"disposition", name(kDispositions, item.disposition)}});
    return {{"knowledgeHead", nullable(view.knowledge_head)},
            {"domains", std::move(domains)},
            {"typedEdges", std::move(edges)},
            {"unassignedCodeSymbols", std::move(symbols)},
            {"driftFindings", std::move(findings)}};
}

Json encode(const DomainProposal& proposal) {
    Json row = {
        {"proposalId", proposal.proposal_id},
        {"candidateId", proposal.candidate_id},
        {"name", proposal.name},
        {"purpose", proposal.purpose},
        {"responsibilities", proposal.responsibilities},
        {"boundary",
         {{"inScope", proposal.boundary.in_scope}, {"outOfScope", proposal.boundary.out_of_scope}}},
        {"assignable", proposal.assignable}};
    if (proposal.ux_critical) row["uxCritical"] = *proposal.ux_critical;
    row["sourceClauseIds"] = proposal.source_clause_ids;
    row["sourceRevision"] = proposal.source_revision;
    row["analysisSnapshotId"] = proposal.analysis_snapshot_id;
    row["expectedHead"] = nullable(proposal.expected_head);
    row["expectedDomainContentHash"] = nullable(proposal.expected_domain_content_hash);
    row["parentCandidateId"] = nullable(proposal.parent_candidate_id);
    row["assumptions"] = proposal.assumptions;
    row["unresolvedQuestions"] = proposal.unresolved_questions;
    auto deterministic = Json::array();
    for (const auto& item : proposal.evidence.deterministic)
        deterministic.push_back({{"clauseId", item.clause_id}, {"reason", item.reason}});
    auto llm = Json::array();
    for (const auto& item : proposal.evidence.llm)
        llm.push_back(
            {{"field", item.field}, {"value", item.value}, {"confidence", item.confidence}});
    auto human = Json::array();
    for (const auto& item : proposal.evidence.human)
        human.push_back(
            {{"field", item.field}, {"value", item.value}, {"reviewRef", item.review_ref}});
    row["evidence"] = {{"deterministic", std::move(deterministic)},
                       {"llm", std::move(llm)},
                       {"human", std::move(human)}};
    return row;
}

Json encode(const DomainAssignmentAction& action) {
    static constexpr auto kActions =
        std::to_array<std::string_view>({"assign-existing", "move", "unassign", "abstain"});
    return {{"proposalId", action.proposal_id},
            {"action", name(kActions, action.action)},
            {"symbol", symbol_json(action.symbol)},
            {"beforeOwner", nullable(action.before_owner)},
            {"afterOwner", nullable(action.after_owner)},
            {"relatedDomainIds", action.related_domain_ids},
            {"confidence", action.confidence},
            {"positiveEvidence", detail::evidence_json(action.positive_evidence)},
            {"negativeEvidence", detail::evidence_json(action.negative_evidence)},
            {"rationale", action.rationale},
            {"analysisSnapshotId", action.analysis_snapshot_id},
            {"expectedHead", nullable(action.expected_head)}};
}

Json encode(const SpecProposals& bundle) {
    Json row = {{"proposals", rows(bundle.proposals)}};
    spread(row, bundle);
    return row;
}

Json encode(const AssignmentProposal& bundle) {
    return {{"action", encode(bundle.action)},
            {"expectedHead", nullable(bundle.expected_head)},
            {"codeRevision", bundle.code_revision}};
}

Json encode(const ReconciliationProposals& bundle) {
    auto findings = Json::array();
    for (const auto& finding : bundle.findings) findings.push_back(finding_json(finding));
    auto proposals = Json::array();
    for (const auto& proposal : bundle.proposals) proposals.push_back(semantic_json(proposal));
    Json row = {{"findings", std::move(findings)}, {"proposals", std::move(proposals)}};
    spread(row, bundle);
    return row;
}

Json encode(const ReviewNoteProposals& bundle) {
    auto proposals = Json::array();
    for (const auto& proposal : bundle.proposals) proposals.push_back(note_json(proposal));
    auto rejected = Json::array();
    for (const auto& item : bundle.rejected)
        rejected.push_back({{"index", item.index},
                            {"reviewRef", nullable(item.review_ref)},
                            {"reason", item.reason}});
    Json row = {{"proposals", std::move(proposals)}, {"rejected", std::move(rejected)}};
    spread(row, bundle);
    return row;
}

Json encode(const GateApplyResult& result) {
    return {{"transaction", encode(result.transaction)},
            {"canonicalCommitted", GateApplyResult::kCanonicalCommitted},
            {"projectionsStale", result.projections_stale},
            {"writtenDomainFiles", result.written_domain_files}};
}

Json encode(const GateBResult& result) {
    return {{"transaction", encode(result.transaction)},
            {"residual", result.residual},
            {"canonicalCommitted", GateBResult::kCanonicalCommitted},
            {"projectionsStale", result.projections_stale}};
}
} // namespace anatomia::knowledge
