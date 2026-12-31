#include "derive_cases.hpp"
#include "knowledge/domain/assignments.hpp"
#include "knowledge/domain/drift.hpp"
#include "knowledge/domain/gate_a.hpp"
#include "knowledge/domain/gate_c.hpp"
#include "knowledge/domain/organization_view.hpp"
#include "knowledge/domain/relation_types.hpp"
#include "knowledge/domain/spec_proposals.hpp"
#include "knowledge/domain/ux_critical.hpp"
#include "knowledge/domain_correspondence/derive.hpp"
#include "knowledge/inspection.hpp"

namespace anatomia::knowledge {
namespace {
GateARequest approval(const cases::Directory& dir) {
    SpecClause one{};
    one.id = "clause:one";
    one.heading = "Ignored";
    one.domain_refs = std::vector<std::string>{"domain:demo/order_%E5%93%81"};
    one.text = "決済処理。 詳細";
    SpecClause two{};
    two.id = "clause:two";
    two.heading = "100% coverage / nested";
    two.text = "A file src/app.ts updates. Second sentence.";
    GateARequest request;
    request.service = "demo";
    request.repo_root = lapilli::fs::to_utf8(dir.scratch_path());
    request.domain_root = detail::artifact_path(request.repo_root, "domain");
    request.knowledge_log_path = detail::artifact_path(request.repo_root, "head.jsonl");
    request.confirm_apply = true;
    request.source_revision = "rev";
    request.analysis_snapshot_id = "snapshot";
    request.review_ref = "R";
    request.proposals =
        propose_domains_from_spec({"demo", {two, one}, "rev", "snapshot", {}}).value();
    return request;
}
GateBRequest assignment(const GateARequest& a, const std::string& head) {
    GateBRequest b;
    b.confirm_apply = true;
    b.repo_root = a.repo_root;
    b.knowledge_log_path = a.knowledge_log_path;
    b.expected_head = head;
    b.code_revision = "rev";
    b.analysis_snapshot_id = a.analysis_snapshot_id;
    b.review_ref = a.review_ref;
    const CodeSymbolEvidence symbol{"code-symbol:demo/one",
                                    "ts",
                                    "update",
                                    "src/app.ts",
                                    4,
                                    6,
                                    "update()",
                                    "update()",
                                    "rev",
                                    "anchor:a"};
    using Signal = AssignmentEvidenceKind;
    std::vector<DomainAssignmentCandidate> candidates{
        {a.proposals.at(0).candidate_id, {{Signal::ExplicitAnnotation, "tag", 1, {}}}},
        {a.proposals.at(1).candidate_id, {{Signal::PathPattern, "file", 0.5, {}}}}};
    b.actions.push_back(analyze_code_assignment(symbol, candidates, {}, "snapshot", head).value());
    return b;
}
GateCRequest change(const GateARequest& a, const GateBRequest& b, const std::string& head) {
    GateCRequest c;
    c.confirm_apply = true;
    c.repo_root = a.repo_root;
    c.workflow_root = a.domain_root;
    c.knowledge_log_path = a.knowledge_log_path;
    c.expected_head = head;
    c.source_revision = "rev";
    c.analysis_snapshot_id = a.analysis_snapshot_id;
    c.review_ref = a.review_ref;
    DomainDriftInput drift;
    drift.domain_id = a.proposals.front().candidate_id;
    drift.symbol_ids = {b.actions.front().symbol.symbol_id};
    drift.expected_symbol_ids = drift.symbol_ids;
    drift.clause_ids = {"clause:two"};
    drift.overlap_domain_ids = std::vector<std::string>{a.proposals.back().candidate_id};
    c.proposals =
        propose_semantic_domain_changes(classify_domain_drift(drift), {"rev", "snapshot", head})
            .value();
    c.kind = SemanticDomainProposal::Kind::Merge;
    c.okf_writes.push_back({detail::artifact_path(a.domain_root, "change.md"), "A\rB\r\n", {}});
    c.operations.emplace_back(RemoveEdge{"domain-uses-code:" + a.proposals.back().candidate_id +
                                         "->" + drift.symbol_ids.front()});
    return c;
}
constexpr auto kApprove =
    "compare three successive approvals, OKF files, evidence and log bytes with Node";
LAPILLI_TEST(kApprove) {
    const auto row = cases::derive_fixture().at("approvals");
    cases::Directory dir;
    const auto a = approval(dir);
    LAPILLI_CHECK_EQ(a.proposals.size(), 2U);
    for (std::size_t i = 0; i < 2; ++i) {
        const auto& expected = row.at("proposals").at(i);
        LAPILLI_CHECK_EQ(a.proposals.at(i).proposal_id, cases::field(expected, "proposalId"));
        LAPILLI_CHECK_EQ(a.proposals.at(i).purpose, cases::field(expected, "purpose"));
        LAPILLI_CHECK_EQ(a.proposals.at(i).name, cases::field(expected, "name"));
    }
    const auto first = apply_gate_a(a).value();
    LAPILLI_CHECK_EQ(first.written_domain_files.size(), 2U);
    for (std::size_t i = 0; i < 2; ++i)
        LAPILLI_CHECK_EQ(
            cases::read_bytes(lapilli::fs::from_utf8(first.written_domain_files.at(i))),
            row.at("okf").at(i).get<std::string>());
    LAPILLI_CHECK(!apply_gate_a(a));
    auto b = assignment(a, first.transaction.transaction_hash);
    LAPILLI_CHECK_EQ(b.actions.front().proposal_id, cases::field(row.at("action"), "proposalId"));
    b.rebuild_projections = []() -> KnowledgeStatus { throw std::runtime_error("projection"); };
    b.residual_analysis = []() -> KnowledgeResult<Json> { return Json{{"remaining", 1}}; };
    const auto second = apply_gate_b(b).value();
    LAPILLI_CHECK(second.projections_stale && second.residual.at("remaining") == 1);
    auto c = change(a, b, second.transaction.transaction_hash);
    LAPILLI_CHECK_EQ(c.proposals.front().proposal_id,
                     cases::field(row.at("changes").front(), "proposalId"));
    const auto third = apply_gate_c(c).value();
    LAPILLI_CHECK_EQ(cases::read_bytes(lapilli::fs::from_utf8(c.okf_writes.front().path)),
                     cases::field(row, "change"));
    b.expected_head = third.transaction.transaction_hash;
    b.actions.front().expected_head = b.expected_head;
    const auto duplicate = apply_gate_b(b);
    LAPILLI_CHECK(!duplicate);
    LAPILLI_CHECK_EQ(duplicate.error().message, cases::field(row, "duplicate"));
    const auto bytes = cases::read_bytes(lapilli::fs::from_utf8(a.knowledge_log_path));
    LAPILLI_CHECK_EQ(bytes, cases::field(row, "bytes"));
    const auto state = replay_knowledge_log(bytes).value();
    const auto view = build_domain_organization_view(state);
    LAPILLI_CHECK_EQ(view.domains.size(), row.at("view").at("domains").size());
    LAPILLI_CHECK_EQ(view.drift_findings.size(), row.at("view").at("driftFindings").size());
    const auto findings = derive_ux_critical_domains(state, {{"a"}, {}});
    const auto critical = ux_critical_domain_ids(findings);
    LAPILLI_CHECK(critical.has(a.proposals.front().candidate_id));
    const std::vector<DetectionDomainImplementors> detected{{"payments", {"a"}}, {"other", {"b"}}};
    LAPILLI_CHECK(resolve_ux_critical_detection_domains(state, critical, detected) ==
                  std::vector<std::string>{"payments"});
}

constexpr auto kGateRollback =
    "reject stale approval, duplicate proposals and restore files on invalid graph";
LAPILLI_TEST(kGateRollback) {
    cases::Directory dir;
    auto a = approval(dir);
    a.confirm_apply = false;
    LAPILLI_CHECK(!apply_gate_a(a));
    a.confirm_apply = true;
    a.source_revision = "changed";
    LAPILLI_CHECK(!apply_gate_a(a));
    a.source_revision = "rev";
    const auto first = apply_gate_a(a).value();
    auto b = assignment(a, first.transaction.transaction_hash);
    b.actions.front().after_owner = "unknown";
    LAPILLI_CHECK(!apply_gate_b(b));
    const auto log = lapilli::fs::from_utf8(a.knowledge_log_path);
    const auto before = cases::read_bytes(log);
    auto c = change(a, b, first.transaction.transaction_hash);
    c.proposals.push_back(c.proposals.front());
    LAPILLI_CHECK(!apply_gate_c(c));
    c.proposals.pop_back();
    c.operations.emplace_back(
        UpsertEdge{{"bad", KnowledgeEdgeKind::DomainOwnsCode, "missing", "invalid", {}}});
    LAPILLI_CHECK(!apply_gate_c(c));
    const auto target = lapilli::fs::from_utf8(c.okf_writes.front().path);
    LAPILLI_CHECK(!std::filesystem::exists(target));
    lapilli::fs::write_file(target, "previous");
    const auto conflict = apply_gate_c(c);
    LAPILLI_CHECK(!conflict && conflict.error().code == KnowledgeError::Conflict);
    LAPILLI_CHECK_EQ(cases::read_bytes(target), "previous");
    LAPILLI_CHECK_EQ(cases::read_bytes(log), before);
    ProposalEnrichment edits;
    edits.parent_candidate_id = nullptr;
    edits.purpose = "changed";
    a.proposals.front().parent_candidate_id = "parent";
    const auto edited =
        apply_proposal_enrichment(a.proposals.front(), edits, {"purpose", "changed", 0.8});
    LAPILLI_CHECK(!edited.parent_candidate_id && edited.evidence.llm.size() == 1);
    LAPILLI_CHECK(a.proposals.front().parent_candidate_id.has_value());
}

constexpr auto kCorrespondence =
    "deduplicate code and follow reversed spec edges while preserving unlinked counts";
LAPILLI_TEST(kCorrespondence) {
    KnowledgeGraph graph;
    const auto node = [&](const std::string& id, KnowledgeNodeKind kind) {
        graph.nodes.set(id, {id, kind, {}, {"rev", "hash", "source", SourceLines{2, 4}}, {}});
    };
    node("program", KnowledgeNodeKind::ProgramDomain);
    node("owner", KnowledgeNodeKind::Domain);
    node("code", KnowledgeNodeKind::CodeSymbol);
    node("free", KnowledgeNodeKind::CodeSymbol);
    node("spec", KnowledgeNodeKind::SpecClause);
    using Edge = KnowledgeEdgeKind;
    graph.edges.set("a", {"a", Edge::ProgramDomainContainsCode, "program", "code", {}});
    graph.edges.set("b", {"b", Edge::ProgramDomainContainsCode, "program", "free", {}});
    graph.edges.set("c", {"c", Edge::DomainOwnsCode, "owner", "code", {}});
    graph.edges.set("d", {"d", Edge::CodeRelatesSpec, "spec", "code", {}});
    graph.edges.set("e", {"e", Edge::CodeRelatesSpec, "code", "spec", {}});
    const auto query = derive_domain_correspondence(graph);
    LAPILLI_CHECK_EQ(query.program_domains.at(0).unlinked_code_symbol_count, 1U);
    LAPILLI_CHECK_EQ(
        query.program_domains.at(0).business_domains.at(0).evidence.spec_clauses.size(), 1U);
    LAPILLI_CHECK_EQ(query.business_domains.at(0).program_domains.at(0).weight, 1U);
    LAPILLI_CHECK_EQ(
        query.spec_clauses.at(0).program_domains.at(0).evidence.spec_clause.line.value(), 2U);
    LAPILLI_CHECK(is_domain_relation_kind("shared-kernel") && !is_domain_relation_kind(nullptr));
    LAPILLI_CHECK_EQ(domain_relation_edge_id({"a", "b"}), "domain-relates-domain:a->b");
}
} // namespace
} // namespace anatomia::knowledge
