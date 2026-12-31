#include "knowledge/domain/review_notes.hpp"

#include "knowledge/derived.hpp"
#include "knowledge/persistence.hpp"

#include <lapilli/crypto.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <array>

namespace anatomia::knowledge {
namespace {
using Kind = DomainReviewNoteKind;
using KnownDomains = lapilli::OrderedSet<std::string>;
constexpr auto kKinds = std::to_array<std::string_view>({"description", "assignment", "other"});
constexpr auto kQuestions = std::to_array<std::string_view>(
    {"Should the domain's purpose or responsibilities be rewritten as this note says?",
     "Which code or spec should this note move into or out of the domain?",
     "What change to the domain definition, if any, does this note ask for?"});
constexpr auto kProjectQuestion =
    "Which domain, if any, does this note concern? It was sent without naming one.";

std::string note_string(const Json& row, std::string_view field) {
    if (!row.contains(field) || !row.at(field).is_string()) return {};
    return row.at(field).get_ref<const std::string&>();
}

// Preserve rejection order and count UTF-16 units after trimming whitespace.
ReviewNoteValidation check_note(AcceptedReviewNote note, const KnownDomains& known) {
    if (note.domain_id) {
        *note.domain_id = lapilli::text::js_trim(*note.domain_id);
        if (note.domain_id->empty()) note.domain_id.reset();
    }
    note.note = lapilli::text::js_trim(note.note);
    note.review_ref = lapilli::text::js_trim(note.review_ref);
    if (note.domain_id && !known.has(*note.domain_id))
        return RejectedReviewNote{"unknown domain " + *note.domain_id};
    if (note.note.empty()) return RejectedReviewNote{"note is required"};
    if (lapilli::text::js_length(note.note) > kReviewNoteMaxLength)
        return RejectedReviewNote{"note exceeds " + std::to_string(kReviewNoteMaxLength) +
                                  " characters"};
    if (note.review_ref.empty()) return RejectedReviewNote{"reviewRef is required"};
    if (static_cast<std::size_t>(note.kind) >= kKinds.size())
        return RejectedReviewNote{"kind must be one of description, assignment, other"};
    return note;
}

std::string proposal_id(const AcceptedReviewNote& note, const SemanticProposalContext& context) {
    Json fields = Json::object();
    fields["domainId"] = note.domain_id ? Json(*note.domain_id) : Json(nullptr);
    fields["note"] = note.note;
    fields["kind"] = kKinds.at(static_cast<std::size_t>(note.kind));
    fields["snapshot"] = context.analysis_snapshot_id;
    return "proposal:domain-review-note/" +
           lapilli::crypto::sha256_hex(lapilli::json::stringify(fields)).substr(0, 20);
}
} // namespace

ReviewNoteValidation validate_review_note(const Json& input, const KnownDomains& known) noexcept {
    try {
        AcceptedReviewNote note;
        if (input.contains("domainId") && !input.at("domainId").is_null()) {
            if (!input.at("domainId").is_string())
                return RejectedReviewNote{"domainId must be a string or null"};
            note.domain_id = note_string(input, "domainId");
        }
        note.note = note_string(input, "note");
        note.review_ref = note_string(input, "reviewRef");
        if (input.contains("kind") && !input.at("kind").is_null()) {
            const auto item = std::ranges::find(kKinds, note_string(input, "kind"));
            note.kind = static_cast<Kind>(item - kKinds.begin());
        }
        return check_note(std::move(note), known);
    } catch (const std::exception& ex) {
        return RejectedReviewNote{ex.what()};
    }
}

ReviewNoteValidation validate_review_note(const DomainReviewNoteInput& input,
                                          const KnownDomains& known) {
    AcceptedReviewNote note;
    if (const auto* id = std::get_if<std::string>(&input.domain_id)) {
        note.domain_id = *id;
    }
    note.note = input.note;
    note.review_ref = input.review_ref;
    note.kind = input.kind.value_or(Kind::Other);
    return check_note(std::move(note), known);
}

KnowledgeResult<std::vector<DomainReviewNoteProposal>> propose_from_review_notes(
    std::span<const AcceptedReviewNote> notes, const SemanticProposalContext& context) {
    try {
        std::vector<DomainReviewNoteProposal> proposals;
        for (const auto& note : notes) {
            DomainReviewNoteProposal proposal;
            static_cast<SemanticProposalContext&>(proposal) = context;
            proposal.proposal_id = proposal_id(note, context);
            proposal.note = note.note;
            proposal.note_kind = note.kind;
            proposal.review_ref = note.review_ref;
            proposal.evidence.human.push_back({note.note, note.review_ref});
            if (note.domain_id)
                proposal.affected_domain_ids.push_back(*note.domain_id);
            else
                proposal.unresolved_questions.emplace_back(kProjectQuestion);
            proposal.unresolved_questions.emplace_back(
                kQuestions.at(static_cast<std::size_t>(note.kind)));
            proposals.push_back(std::move(proposal));
        }
        std::stable_sort(proposals.begin(), proposals.end(), [](const auto& a, const auto& b) {
            return detail::precedes_id(a.proposal_id, b.proposal_id);
        });
        return proposals;
    } catch (const std::exception& ex) {
        return detail::knowledge_failure(KnowledgeError::InvalidInput, ex.what());
    }
}
} // namespace anatomia::knowledge
