#include "../../knowledge/derive_cases.hpp"
#include "cache/store.hpp"
#include "domains/discovery/investigate_orphans.hpp"
#include "domains/workflow/apply_approved.hpp"
#include "domains/workflow/gate_a_approval.hpp"
#include "domains/workflow/support.hpp"

namespace anatomia::domains {
namespace {
namespace cases = knowledge::cases;
struct Baseline {
    cases::Directory dir;
    Json fixture = cases::derive_fixture().at("workflow");
    std::string repo = lapilli::fs::to_utf8(dir.scratch_path());
    std::string ontology = domains_dir(repo);
    ApplyGateAApprovalInput input;
    Baseline() {
        input.repo_root = repo;
        input.ontology_dir = ontology;
        input.expected_snapshot_id = "baseline";
        input.drafts = parse_drafts(cases::field(fixture, "reply")).value();
        input.compute_snapshot = [](auto) -> WorkflowResult<std::string> {
            return std::string{"baseline"};
        };
    }
};
discovery::OrphanInvestigation evidence() {
    discovery::OrphanFeatureGroup group{
        "g",   "src/ui",
        "dir", "ui",
        1,     1,
        0.625, {{AnchorId{"anchor"}, "show", "show()", "show()", {}, "src/ui/page.ts", 2, 7}}};
    discovery::OrphanInvestigation data{};
    data.snapshot_id = "analysis";
    data.candidate_groups.push_back(std::move(group));
    return data;
}
ApprovedOrphanDomainProposal proposed(const Json& row,
                                      const discovery::OrphanInvestigation& source) {
    SpecClause clause{};
    clause.id = "c1";
    clause.heading = "Orders / Edit";
    clause.source_file = "spec/orders.md";
    clause.text = "Edit   an order.";
    const std::vector<SpecClause> clauses{clause};
    const auto& group = source.candidate_groups.front();
    LAPILLI_CHECK_EQ(assemble_orphan_proposal_prompt(group, clauses),
                     cases::field(row, "orphanPrompt"));
    std::size_t calls = 0;
    const DraftCompletion fixed = [&](auto) -> Expected<std::string, DomainDiagnostic> {
        ++calls;
        return cases::field(row, "orphanReply");
    };
    auto cache = cache::create_memory_store();
    OrphanProposalOptions options;
    options.cache = cache.get();
    auto proposals = synthesize_orphan_domain_proposals(source, clauses, fixed, options).value();
    const auto cached = synthesize_orphan_domain_proposals(source, clauses, fixed, options).value();
    LAPILLI_CHECK_EQ(calls, 1U);
    LAPILLI_CHECK(cache->get(cases::field(row, "orphanKey")).has_value());
    LAPILLI_CHECK_EQ(cached.at(0).proposal_id, proposals.at(0).proposal_id);
    LAPILLI_CHECK_EQ(cached.at(0).proposal_id, cases::field(row.at("proposal"), "proposalId"));
    LAPILLI_CHECK_EQ(orphan_spec_snapshot_id(clauses).value(), cached.at(0).spec_snapshot_id);
    LAPILLI_CHECK(cached.at(0).domain.path_patterns == membership_patterns(group));
    return {std::move(proposals.at(0)), " verified "};
}
constexpr auto kApproval =
    "persist the reviewed snapshot and require explicit updates to locked domain drafts";
LAPILLI_TEST(kApproval) {
    Baseline state;
    LAPILLI_CHECK(!require_gate_a_approval(state.repo, state.ontology));
    state.input.expected_snapshot_id = "old";
    const auto stale = apply_gate_a_approval(state.input);
    LAPILLI_CHECK(!stale && std::holds_alternative<GateAApprovalConflictError>(
                                std::get<WorkflowCause>(stale.error())));
    state.input.expected_snapshot_id = "baseline";
    const auto saved = apply_gate_a_approval(state.input).value();
    LAPILLI_CHECK_EQ(saved.gate.ontology_snapshot_id,
                     cases::field(state.fixture.at("approved"), "ontologySnapshotId"));
    LAPILLI_CHECK_EQ(saved.applied.accepted.at(0), "Orders");
    const auto checked = require_gate_a_approval(state.repo, state.ontology).value();
    LAPILLI_CHECK_EQ(checked.ontology_snapshot_id,
                     editable_domains_snapshot_id(saved.definitions).value());
    state.input.drafts.front().description = "Change";
    const auto locked = apply_gate_a_approval(state.input);
    LAPILLI_CHECK(!locked && std::holds_alternative<GateAOverrideRequiredError>(
                                 std::get<WorkflowCause>(locked.error())));
    state.input.override_names = workflow::Names{"Orders"};
    const auto override = apply_gate_a_approval(state.input).value();
    LAPILLI_CHECK_EQ(override.applied.overridden.at(0), "Orders");
    LAPILLI_CHECK(override.gate.ontology_snapshot_id != checked.ontology_snapshot_id);
    lapilli::fs::write_file(lapilli::fs::from_utf8(domain_discovery_gate_path(state.repo)), "{}");
    LAPILLI_CHECK(!require_gate_a_approval(state.repo, state.ontology));
}
constexpr auto kOrphan =
    "validate evidence and restore the approved baseline if saving the refreshed marker fails";
LAPILLI_TEST(kOrphan) {
    Baseline state;
    const auto initial = apply_gate_a_approval(state.input).value();
    const auto source = evidence();
    const auto proposal = proposed(state.fixture, source);
    const auto markdown = cases::field(state.fixture, "markdown");
    LAPILLI_CHECK_EQ(render_approved_domain_spec(proposal).value(), markdown);
    const auto spec = approved_domain_spec_relative_path(proposal.domain.name).value();
    const auto path = state.dir.scratch_path() / lapilli::fs::from_utf8(spec);
    ApproveOrphanDomainInput input{state.repo,
                                   state.ontology,
                                   {proposal},
                                   "analysis",
                                   [&]() -> WorkflowResult<CurrentOrphanApprovalEvidence> {
                                       return CurrentOrphanApprovalEvidence{
                                           "analysis", proposal.spec_snapshot_id,
                                           source.candidate_groups};
                                   }};
    input.proposals.front().evidence.clear();
    LAPILLI_CHECK(!approve_and_apply_orphan_domains(input));
    input.proposals = {proposal};
    input.proposals.front().evidence.front().file = "ignored";
    GateBApprovalPersistence fail;
    fail.save_approval = [](auto, auto, auto) -> WorkflowResult<DomainDiscoveryGateState> {
        return workflow::failure("simulated persistence failure", WorkflowError::Io);
    };
    LAPILLI_CHECK(!approve_and_apply_orphan_domains(input, &fail));
    LAPILLI_CHECK(!std::filesystem::exists(path));
    LAPILLI_CHECK_EQ(
        require_gate_a_approval(state.repo, state.ontology).value().ontology_snapshot_id,
        initial.gate.ontology_snapshot_id);
    const auto saved = approve_and_apply_orphan_domains(input).value();
    LAPILLI_CHECK_EQ(saved.gate.ontology_snapshot_id,
                     cases::field(state.fixture.at("refreshed"), "ontologySnapshotId"));
    LAPILLI_CHECK_EQ(cases::read_bytes(path), markdown);
    LAPILLI_CHECK_EQ(saved.written_domains.size(), 1U);
    LAPILLI_CHECK_EQ(saved.written_specs.at(0), spec);
    LAPILLI_CHECK(!approve_and_apply_orphan_domains(input));
    const auto duplicate = save_approved_domain_specs(state.repo, std::span{&proposal, 1});
    LAPILLI_CHECK(duplicate && duplicate->empty());
}
} // namespace
} // namespace anatomia::domains
