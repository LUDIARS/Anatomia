#include "domains/workflow/json.hpp"

#include "domains/authoring/json.hpp"
#include "domains/discovery/json.hpp"

namespace anatomia::domains {

Json to_json(const GeneratedDomainSpecDraft& spec) {
    return {{"title", spec.title},
            {"purpose", spec.purpose},
            {"responsibilities", spec.responsibilities},
            {"inScope", spec.in_scope},
            {"outOfScope", spec.out_of_scope},
            {"dependencies", spec.dependencies},
            {"acceptanceCriteria", spec.acceptance_criteria},
            {"assumptions", spec.assumptions},
            {"openQuestions", spec.open_questions}};
}

Json to_json(const OrphanDomainProposal& proposal) {
    auto evidence = Json::array();
    for (const auto& function : proposal.evidence) evidence.push_back(discovery::to_json(function));
    return {{"proposalId", proposal.proposal_id},
            {"snapshotId", proposal.snapshot_id},
            {"specSnapshotId", proposal.spec_snapshot_id},
            {"groupId", proposal.group_id},
            {"origin", OrphanDomainProposal::kOrigin},
            {"domain", to_json(proposal.domain)},
            {"spec", to_json(proposal.spec)},
            {"evidence", std::move(evidence)}};
}

Json to_json(const DomainDiscoveryGateState& gate) {
    return {{"version", DomainDiscoveryGateState::kVersion},
            {"baselineSnapshotId", gate.baseline_snapshot_id},
            {"ontologySnapshotId", gate.ontology_snapshot_id}};
}

Json to_json(const GateAReconcileSummary& summary) {
    return {{"added", summary.added},           {"updated", summary.updated},
            {"accepted", summary.accepted},     {"preserved", summary.preserved},
            {"overridden", summary.overridden}, {"total", summary.total}};
}

} // namespace anatomia::domains
