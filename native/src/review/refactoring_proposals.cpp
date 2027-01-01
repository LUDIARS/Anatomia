// @spec リファクタリング提案生成 + 調整タスク発行 (task sink)
#include "review/refactoring_proposals.hpp"

#include "frameworks/scan_text.hpp"
#include "knowledge/canonical_json.hpp"
#include "review/locator.hpp"

#include <lapilli/crypto.hpp>

#include <algorithm>
#include <utility>

namespace anatomia::review {
namespace {
using frameworks::scan::compare;
constexpr std::size_t kIdDigits = 24;

ReviewResult<std::string> canonical(const Json& value) {
    auto text = knowledge::canonical_json(value);
    if (!text) return Unexpected{ReviewFailure{ReviewError::Input, text.error().message}};
    return std::move(*text);
}
} // namespace

std::string to_string(RefactoringSignalRule rule) {
    switch (rule) {
        case RefactoringSignalRule::Misfit: return "misfit";
        case RefactoringSignalRule::LowCohesion: return "low-cohesion";
        case RefactoringSignalRule::LayerViolation: return "layer-violation";
        case RefactoringSignalRule::Cycle: return "cycle";
        case RefactoringSignalRule::StructuralDup: return "structural-dup";
    }
    return {};
}

std::string to_string(RefactoringAction action) {
    switch (action) {
        case RefactoringAction::Move: return "move";
        case RefactoringAction::SplitModule: return "split-module";
        case RefactoringAction::BreakCycle: return "break-cycle";
        case RefactoringAction::Dedupe: return "dedupe";
        case RefactoringAction::LayerFix: return "layer-fix";
    }
    return {};
}

Json to_json(const RefactoringProposal& proposal) {
    auto targets = Json::array();
    for (const auto& target : proposal.targets)
        targets.push_back(
            {{"stableId", target.stable_id}, {"file", target.file}, {"line", target.line}});
    Json result{{"rule", to_string(proposal.rule)},
                {"action", to_string(proposal.action)},
                {"targets", std::move(targets)},
                {"evidence",
                 {{"metric", proposal.evidence.metric},
                  {"value", proposal.evidence.value},
                  {"threshold", proposal.evidence.threshold},
                  {"detail", proposal.evidence.detail}}},
                {"impactRadius",
                 {{"codeSymbols", proposal.impact_radius.code_symbols},
                  {"modules", proposal.impact_radius.modules},
                  {"domains", proposal.impact_radius.domains}}},
                {"proposalId", proposal.proposal_id}};
    if (proposal.task)
        result["task"] = {
            {"id", proposal.task->id},
            {"status",
             proposal.task->status == RefactoringProposal::Task::Status::Open ? "open" : "done"}};
    return result;
}

// The measured value, the wording and the positions are left out, so the identity stays the same
// while the finding does.
ReviewResult<std::string> refactoring_proposal_id(const RefactoringIdentity& signal) {
    lapilli::OrderedSet<std::string> ids;
    for (const auto& target : signal.targets) ids.add(target.stable_id);
    auto sorted = ids.values();
    detail::sort_text(sorted);
    const auto text = canonical(
        {{"rule", to_string(signal.rule)},
         {"action", to_string(signal.action)},
         {"targetStableIds", sorted},
         {"threshold",
          {{"metric", signal.evidence.metric}, {"threshold", signal.evidence.threshold}}}});
    if (!text) return Unexpected{text.error()};
    try {
        return "proposal:refactor:" + lapilli::crypto::sha256_hex(*text).substr(0, kIdDigits);
    } catch (const lapilli::crypto::CryptoError& error) {
        return Unexpected{ReviewFailure{ReviewError::Digest, error.what()}};
    }
}

ReviewResult<std::vector<RefactoringProposal>> build_refactoring_proposals(
    std::span<const RefactoringSignal> signals) {
    struct Candidate {
        RefactoringProposal proposal;
        std::string text;
    };
    std::vector<Candidate> candidates;
    for (const auto& signal : signals) {
        Candidate candidate;
        static_cast<RefactoringSignal&>(candidate.proposal) = signal;
        std::ranges::stable_sort(candidate.proposal.targets, [](const auto& a, const auto& b) {
            if (const auto order = compare(a.stable_id, b.stable_id)) return order < 0;
            if (const auto order = compare(a.file, b.file)) return order < 0;
            return a.line < b.line;
        });
        auto id = refactoring_proposal_id(signal);
        if (!id) return Unexpected{id.error()};
        candidate.proposal.proposal_id = std::move(*id);
        auto text = canonical(to_json(candidate.proposal));
        if (!text) return Unexpected{text.error()};
        candidate.text = std::move(*text);
        candidates.push_back(std::move(candidate));
    }
    std::ranges::stable_sort(candidates, [](const auto& a, const auto& b) {
        if (const auto order = compare(a.proposal.proposal_id, b.proposal.proposal_id))
            return order < 0;
        return compare(a.text, b.text) < 0;
    });
    // The first candidate of each identity stays.
    std::vector<RefactoringProposal> result;
    for (auto& candidate : candidates)
        if (result.empty() || result.back().proposal_id != candidate.proposal.proposal_id)
            result.push_back(std::move(candidate.proposal));
    return result;
}
} // namespace anatomia::review
