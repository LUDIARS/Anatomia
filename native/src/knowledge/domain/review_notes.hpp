// Domain: domain-modeling
#pragma once

#include "common/types.hpp"
#include "knowledge/domain/drift.hpp"
#include "knowledge/error.hpp"

#include <lapilli/ordered.hpp>

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace anatomia::knowledge {

enum class DomainReviewNoteKind { Description, Assignment, Other };
inline constexpr std::size_t kReviewNoteMaxLength = 4000;

// Preserve omitted and explicitly empty domain references through validation.
struct DomainReviewNoteInput {
    OptionalNullable<std::string> domain_id;
    std::string note;
    std::string review_ref;
    std::optional<DomainReviewNoteKind> kind;
};

// Carry the validated note and review reference into proposal generation.
struct AcceptedReviewNote {
    std::optional<std::string> domain_id;
    std::string note;
    std::string review_ref;
    DomainReviewNoteKind kind = DomainReviewNoteKind::Other;
};

// Keep human evidence and the approval requirement attached to the proposed edit.
struct DomainReviewNoteProposal : SemanticProposalContext {
    struct HumanNote {
        static constexpr std::string_view kField = "note";
        std::string value;
        std::string review_ref;
    };
    struct Evidence {
        std::vector<HumanNote> human;
    };
    static constexpr std::string_view kKind = "review-note";
    static constexpr std::string_view kRequiresGate = "gate-a";
    std::string proposal_id;
    DomainReviewNoteKind note_kind = DomainReviewNoteKind::Other;
    std::vector<std::string> affected_domain_ids;
    std::string note;
    std::string review_ref;
    Evidence evidence;
    std::vector<std::string> unresolved_questions;
};

// Explain why an individual note cannot be proposed.
struct RejectedReviewNote {
    std::string reason;
};
using ReviewNoteValidation = std::variant<AcceptedReviewNote, RejectedReviewNote>;

// Preserve invalid field types for the per-note rejection diagnostics at the adapter boundary.
[[nodiscard]] ReviewNoteValidation validate_review_note(
    const Json& input, const lapilli::OrderedSet<std::string>& known_domain_ids) noexcept;
// Check length, reference and target domain constraints on a typed note.
[[nodiscard]] ReviewNoteValidation validate_review_note(
    const DomainReviewNoteInput& input, const lapilli::OrderedSet<std::string>& known_domain_ids);
// Attach the reviewed snapshot and human evidence to accepted notes.
[[nodiscard]] KnowledgeResult<std::vector<DomainReviewNoteProposal>> propose_from_review_notes(
    std::span<const AcceptedReviewNote> notes, const SemanticProposalContext& context);

} // namespace anatomia::knowledge
