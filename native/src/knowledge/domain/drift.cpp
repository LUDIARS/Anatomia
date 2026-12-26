#include "knowledge/domain/drift.hpp"

#include "knowledge/derived.hpp"
#include "knowledge/persistence.hpp"

#include <lapilli/crypto.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <set>

namespace anatomia::knowledge {
namespace {
using Drift = DomainDriftKind;
using Gate = DomainDriftFinding::Disposition;
using Strings = std::vector<std::string>;
using Proposal = SemanticDomainProposal;
Strings ordered(Strings input) {
    std::ranges::sort(input, lapilli::text::JsLess{});
    return input;
}
Proposal drift_proposal(const DomainDriftFinding& finding, const SemanticProposalContext& context) {
    const bool merge = finding.kind == Drift::Overlap;
    const std::string kind = merge ? "merge" : "split";
    Proposal result;
    result.kind = merge ? Proposal::Kind::Merge : Proposal::Kind::Split;
    result.affected_domain_ids = ordered(finding.domain_ids);
    result.affected_symbol_ids = ordered(finding.symbol_ids);
    result.affected_clause_ids = ordered(finding.clause_ids);
    result.analysis_snapshot_id = context.analysis_snapshot_id;
    result.expected_head = context.expected_head;
    result.source_revision = context.source_revision;
    result.evidence = finding.evidence;
    result.unresolved_questions = {
        merge ? "Should these responsibilities share one approved boundary?"
              : "Which authored responsibility defines each resulting boundary?"};
    const Json key = {{"kind", kind},
                      {"domainIds", result.affected_domain_ids},
                      {"symbolIds", result.affected_symbol_ids},
                      {"clauseIds", result.affected_clause_ids},
                      {"snapshot", context.analysis_snapshot_id}};
    result.proposal_id = "proposal:domain-" + kind + "/" +
                         lapilli::crypto::sha256_hex(lapilli::json::stringify(key)).substr(0, 20);
    return result;
}
} // namespace

std::vector<DomainDriftFinding> classify_domain_drift(const DomainDriftInput& input) {
    std::vector<DomainDriftFinding> findings;
    const Strings group{input.domain_id};
    const auto& symbols = input.symbol_ids;
    const auto& clauses = input.clause_ids;
    if (input.hierarchy_valid == false)
        findings.push_back(
            {Drift::HierarchyInvalid, group, {}, {}, {"hierarchy validation failed"}, Gate::GateC});
    if (input.stale_clause_ids && !input.stale_clause_ids->empty())
        findings.push_back({Drift::StaleSpecLink,
                            group,
                            {},
                            *input.stale_clause_ids,
                            {"linked clause revision is stale"},
                            Gate::GateB});
    if (input.contradicts_boundary.value_or(false))
        findings.push_back({Drift::Contradiction,
                            group,
                            symbols,
                            clauses,
                            {"implementation contradicts approved boundary"},
                            Gate::GateC});
    if (input.overlap_domain_ids && !input.overlap_domain_ids->empty()) {
        std::set<std::string, lapilli::text::JsLess> overlap(input.overlap_domain_ids->begin(),
                                                             input.overlap_domain_ids->end());
        overlap.insert(input.domain_id);
        findings.push_back({Drift::Overlap,
                            {overlap.begin(), overlap.end()},
                            symbols,
                            clauses,
                            {"the same responsibility is claimed by multiple semantic domains"},
                            Gate::GateC});
    }
    if (input.boundary_drift_evidence && !input.boundary_drift_evidence->empty())
        findings.push_back({Drift::BoundaryDrift, group, symbols, clauses,
                            *input.boundary_drift_evidence, Gate::GateC});
    if (!clauses.empty() && symbols.empty())
        findings.push_back({Drift::SpecOnly,
                            group,
                            {},
                            clauses,
                            {"approved specification has no implementor"},
                            Gate::None});
    else if (clauses.empty() && !symbols.empty())
        findings.push_back({Drift::CodeOnly,
                            group,
                            symbols,
                            {},
                            {"implementation has no approved specification"},
                            Gate::GateA});
    const std::set<std::string> expected(input.expected_symbol_ids.begin(),
                                         input.expected_symbol_ids.end());
    Strings unexpected;
    for (const auto& id : symbols)
        if (!expected.contains(id)) unexpected.push_back(id);
    if (!unexpected.empty())
        findings.push_back({Drift::WrongMembership,
                            group,
                            unexpected,
                            clauses,
                            {"owner differs from approved assignment evidence"},
                            Gate::GateB});
    if (findings.empty())
        findings.push_back({Drift::Aligned,
                            group,
                            symbols,
                            clauses,
                            {"specification and assignments agree"},
                            Gate::None});
    return findings;
}
KnowledgeResult<std::vector<SemanticDomainProposal>> propose_semantic_domain_changes(
    std::span<const DomainDriftFinding> findings, const SemanticProposalContext& context) {
    try {
        std::vector<Proposal> result;
        for (const auto& finding : findings)
            if (finding.kind == Drift::Overlap || finding.kind == Drift::BoundaryDrift)
                result.push_back(drift_proposal(finding, context));
        std::ranges::stable_sort(result, detail::precedes_id, &Proposal::proposal_id);
        return result;
    } catch (const std::exception& ex) {
        return detail::knowledge_failure(KnowledgeError::Analysis, ex.what());
    }
}
} // namespace anatomia::knowledge
