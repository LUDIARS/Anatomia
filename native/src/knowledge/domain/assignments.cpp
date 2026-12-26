#include "knowledge/domain/assignments.hpp"

#include "knowledge/derived.hpp"
#include "knowledge/persistence.hpp"

#include <lapilli/crypto.hpp>

#include <algorithm>
#include <cmath>

namespace anatomia::knowledge {
namespace {
using Candidate = DomainAssignmentCandidate;
using Signal = AssignmentEvidenceKind;
using Action = AssignmentActionKind;
double support(const Candidate& candidate) {
    double positive = 0, negative = 0;
    for (const auto& signal : candidate.evidence) {
        if (signal.kind == Signal::NegativeBoundary)
            negative += signal.confidence;
        else
            positive += signal.confidence;
    }
    return positive - negative;
}

void choose_assignment(DomainAssignmentAction& result, const std::vector<Candidate>& ranked) {
    if (ranked.empty()) return;
    const auto& best = ranked.front();
    const auto score = support(best);
    result.confidence = std::clamp(score, 0.0, 1.0);
    const bool tied = ranked.size() > 1 && std::abs(score - support(ranked.at(1))) < 0.1;
    bool authoritative = false;
    for (const auto& signal : best.evidence) {
        if (signal.kind == Signal::ExplicitAnnotation || signal.kind == Signal::RatifiedSpecLink)
            authoritative = true;
        if (signal.kind == Signal::NegativeBoundary)
            result.negative_evidence.push_back(signal);
        else
            result.positive_evidence.push_back(signal);
    }
    if (authoritative && !tied && score >= 0.75) {
        result.after_owner = best.domain_id;
        if (!best.domain_id.empty() && result.before_owner != result.after_owner)
            result.action = result.before_owner ? Action::Move : Action::AssignExisting;
    } else if (result.before_owner && !result.before_owner->empty() &&
               result.positive_evidence.empty()) {
        result.action = Action::Unassign;
        result.after_owner.reset();
    }
    for (std::size_t i = 1; i < ranked.size(); ++i)
        if (support(ranked[i]) > 0.4) result.related_domain_ids.push_back(ranked[i].domain_id);
}
} // namespace
KnowledgeResult<DomainAssignmentAction> analyze_code_assignment(
    const CodeSymbolEvidence& symbol, std::span<const Candidate> candidates,
    std::optional<std::string_view> before_owner, std::string_view analysis_snapshot_id,
    std::optional<std::string_view> expected_head) {
    try {
        std::vector<Candidate> ranked(candidates.begin(), candidates.end());
        std::stable_sort(ranked.begin(), ranked.end(), [](const auto& a, const auto& b) {
            const auto difference = support(a) - support(b);
            return difference > 0 ||
                   (!(difference < 0) && detail::precedes_id(a.domain_id, b.domain_id));
        });
        DomainAssignmentAction result;
        result.symbol = symbol;
        result.analysis_snapshot_id = analysis_snapshot_id;
        result.expected_head = expected_head;
        result.before_owner = before_owner;
        result.after_owner = before_owner;
        result.proposal_id =
            "proposal:assignment/" +
            lapilli::crypto::sha256_hex(symbol.symbol_id + "\n" + result.analysis_snapshot_id)
                .substr(0, 20);
        choose_assignment(result, ranked);
        result.rationale = "No unique authoritative evidence supports an ownership change.";
        if (result.action != Action::Abstain) {
            const std::string verb = result.action == Action::Move       ? "move"
                                     : result.action == Action::Unassign ? "unassign"
                                                                         : "assign-existing";
            result.rationale = verb + " is supported by exact symbol evidence at " +
                               symbol.source_path + ":" + std::to_string(symbol.start_line) + ".";
        }
        return result;
    } catch (const std::exception& error) {
        return detail::knowledge_failure(KnowledgeError::Analysis, error.what());
    }
}
} // namespace anatomia::knowledge
