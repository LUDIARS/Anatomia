#include "core/analyze.hpp"
#include "derive_cases.hpp"
#include "knowledge/application/manager_port.hpp"
#include "knowledge/refactoring_tasks.hpp"
#include "project/manager.hpp"
#include "review/refactoring_proposals.hpp"

namespace anatomia::knowledge {
namespace {
KnowledgeProjectPort local_port(const cases::Directory& dir) {
    KnowledgeProjectPort port;
    port.project = std::make_shared<project::Project>(cases::demo_project(dir));
    auto ctx = std::make_shared<core::AnalysisContext>();
    ctx->repo_path = port.project->root_path;
    graph::CodeGraph graph;
    CodeNode node;
    node.id = AnchorId{"a"};
    node.name = "f";
    node.source_range = {{2, 0}, {4, 0}, ctx->repo_path + "/src/a.ts"};
    graph.nodes.set(node.id, node);
    ctx->graph = graph::InMemoryCodeGraph{std::move(graph)};
    SpecClause clause{};
    clause.id = "clause:one";
    clause.heading = "Demo";
    clause.text = "Flow";
    ctx->spec_clauses = std::vector<SpecClause>{clause};
    port.context = [ctx]() -> KnowledgeResult<std::shared_ptr<const core::AnalysisContext>> {
        return std::shared_ptr<const core::AnalysisContext>{ctx};
    };
    port.refresh = port.context;
    port.fingerprint = []() -> KnowledgeResult<std::string> { return std::string{"stamp"}; };
    return port;
}
constexpr auto kDomainApp =
    "derive, approve and query ownership with project-scoped revision guards";
LAPILLI_TEST(kDomainApp) {
    cases::Directory dir;
    auto app = DomainKnowledgeApplication::create(local_port(dir)).value();
    LAPILLI_CHECK(!DomainKnowledgeApplication::create({}));
    LAPILLI_CHECK(!knowledge_port_from_manager({}));
    const auto manager = std::make_shared<project::ProjectManager>();
    LAPILLI_CHECK(!knowledge_port_from_manager(manager, "absent"));
    const auto preview = app.propose_from_spec().value();
    LAPILLI_CHECK_EQ(preview.source_revision, "sha256:stamp");
    LAPILLI_CHECK_EQ(preview.proposals.size(), 1U);
    const auto owner = preview.proposals.front().candidate_id;
    LAPILLI_CHECK_EQ(app.query().value().unassigned_code_symbols.size(), 1U);
    const auto first = app.gate_a({true, preview.proposals, {}, {}, "ref"}).value();
    LAPILLI_CHECK(!app.propose_assignment("missing", owner));
    const auto assignment = app.propose_assignment("a", owner).value();
    LAPILLI_CHECK_EQ(assignment.expected_head.value(), first.transaction.transaction_hash);
    const auto applied = app.gate_b({true,
                                     {assignment.action},
                                     assignment.expected_head,
                                     assignment.code_revision,
                                     "ref"})
                             .value();
    LAPILLI_CHECK(applied.residual.at("clauses") == 1 && applied.residual.at("codeSymbols") == 1);
    LAPILLI_CHECK(app.query().value().unassigned_code_symbols.empty());
    LAPILLI_CHECK_EQ(app.correspondence().value().business_domains.size(), 1U);
    const std::vector<DomainReviewNoteInput> notes{{owner, "comment", "R", {}},
                                                   {std::string{"missing"}, "note", "S", {}}};
    const auto reviewed = app.propose_from_review_notes(notes).value();
    LAPILLI_CHECK_EQ(reviewed.rejected.at(0).index, 1U);
    LAPILLI_CHECK_EQ(reviewed.proposals.size(), 1U);
    DomainDriftInput drift;
    drift.domain_id = owner;
    drift.boundary_drift_evidence = std::vector<std::string>{"boundary"};
    const auto changes = app.propose_reconciliation(std::span{&drift, 1}).value();
    LAPILLI_CHECK_EQ(changes.proposals.size(), 1U);
    GateCApproval edit;
    edit.okf_writes.push_back({"../outside", "text", {}});
    const auto rejected = app.gate_c(edit);
    LAPILLI_CHECK(!rejected && rejected.error().message.starts_with("semantic OKF path escapes"));
}

constexpr auto kTask =
    "issue once through an in-memory task sink and compare the persisted task to Node";
LAPILLI_TEST(kTask) {
    cases::Directory dir;
    const auto port = local_port(dir);
    std::size_t count = 0;
    RefactoringTaskSink sink;
    sink.issue = [&](const auto&) -> KnowledgeResult<RefactoringTask> {
        ++count;
        return RefactoringTask{"task/1", RefactoringTaskStatus::Open};
    };
    auto service = RefactoringTaskService::create(port, sink).value();
    const Json proposal = {
        {"proposalId", "refactoring-proposal:demo/f"},
        {"rule", "misfit"},
        {"action", "move"},
        {"targets", {{{"stableId", "a"}, {"file", "src/a.ts"}, {"line", 2}}}},
        {"evidence", {{"metric", "weight"}, {"value", 4}, {"threshold", 3}, {"detail", "move"}}},
        {"impactRadius", {{"codeSymbols", 1}, {"modules", 1}, {"domains", 1}}}};
    LAPILLI_CHECK_EQ(service.issue(proposal).value().id, "task/1");
    LAPILLI_CHECK_EQ(service.issue(proposal).value().id, "task/1");
    LAPILLI_CHECK_EQ(count, 1U);
    const auto bytes =
        cases::read_bytes(dir.scratch_path() / "spec/data/domain-map/demo.knowledge.jsonl");
    LAPILLI_CHECK_EQ(bytes, cases::field(cases::derive_fixture(), "task"));
}
} // namespace
} // namespace anatomia::knowledge
