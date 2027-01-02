#pragma once

#include "knowledge/types.hpp"

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::knowledge {

// Spell out which responsibilities fall within and outside the domain.
struct DomainBoundary {
    std::vector<std::string> in_scope;
    std::vector<std::string> out_of_scope;
};

// Keep source clauses, revision checks and each origin of evidence for review.
struct DomainProposal {
    struct ClauseEvidence {
        std::string clause_id;
        std::string reason;
    };
    struct ModelEvidence {
        std::string field;
        std::string value;
        double confidence = 0;
    };
    struct HumanEvidence {
        std::string field;
        std::string value;
        std::string review_ref;
    };
    struct Evidence {
        std::vector<ClauseEvidence> deterministic;
        std::vector<ModelEvidence> llm;
        std::vector<HumanEvidence> human;
    };
    std::string proposal_id;
    std::string candidate_id;
    std::string name;
    std::string purpose;
    std::vector<std::string> responsibilities;
    DomainBoundary boundary;
    bool assignable = false;
    std::optional<bool> ux_critical;
    std::vector<std::string> source_clause_ids;
    std::string source_revision;
    std::string analysis_snapshot_id;
    std::optional<std::string> expected_head;
    std::optional<std::string> expected_domain_content_hash;
    std::optional<std::string> parent_candidate_id;
    std::vector<std::string> assumptions;
    std::vector<std::string> unresolved_questions;
    Evidence evidence;
    // The document an approval sent back. Its fingerprint covers the text as received.
    std::shared_ptr<const Json> received = nullptr;
};

// A child-to-parent containment link within the approved hierarchy.
struct DomainHierarchyEdge {
    std::string child_id;
    std::string parent_id;
};

// The persisted definition and revision against which future edits are checked.
struct ApprovedDomain {
    std::string id;
    std::string name;
    std::string purpose;
    std::vector<std::string> responsibilities;
    DomainBoundary boundary;
    bool assignable = false;
    std::optional<bool> ux_critical;
    std::vector<std::string> aliases;
    RevisionEvidence revision;
};

enum class AssignmentActionKind { AssignExisting, Move, Unassign, Abstain };
enum class AssignmentEvidenceKind {
    ExplicitAnnotation,
    RatifiedSpecLink,
    Signature,
    CallNeighborhood,
    PathPattern,
    NamePattern,
    NegativeBoundary
};

// Locate and identify an analyzed symbol independently of its proposed owner.
struct CodeSymbolEvidence {
    std::string symbol_id;
    std::string language;
    std::string qualified_name;
    std::string source_path;
    std::size_t start_line = 0;
    std::size_t end_line = 0;
    std::string signature;
    std::string signature_shape;
    std::string source_revision;
    std::string content_fingerprint;
};

// Collect the weighted signals supporting a particular owning domain.
struct DomainAssignmentCandidate {
    struct Evidence {
        AssignmentEvidenceKind kind{};
        std::string detail;
        double confidence = 0;
        std::optional<std::string> source_anchor;
    };
    std::string domain_id;
    std::vector<Evidence> evidence;
};

// State an ownership recommendation, competing evidence and head precondition.
struct DomainAssignmentAction {
    std::string proposal_id;
    AssignmentActionKind action = AssignmentActionKind::Abstain;
    CodeSymbolEvidence symbol;
    std::optional<std::string> before_owner;
    std::optional<std::string> after_owner;
    std::vector<std::string> related_domain_ids;
    double confidence = 0;
    std::vector<DomainAssignmentCandidate::Evidence> positive_evidence;
    std::vector<DomainAssignmentCandidate::Evidence> negative_evidence;
    std::string rationale;
    std::string analysis_snapshot_id;
    std::optional<std::string> expected_head;
    // The document an approval sent back. Its evidence is stored as received.
    std::shared_ptr<const Json> received = nullptr;
    // Why the sent symbol cannot be read. It counts only after the staleness checks, except when
    // there is no document at all.
    std::optional<std::string> malformed = std::nullopt;
};

enum class DomainDriftKind {
    Aligned,
    SpecOnly,
    CodeOnly,
    WrongMembership,
    Overlap,
    BoundaryDrift,
    StaleSpecLink,
    Contradiction,
    HierarchyInvalid
};

// Describe disagreement between spec and code and route it to an approval gate.
struct DomainDriftFinding {
    enum class Disposition { GateA, GateB, GateC, None };
    DomainDriftKind kind{};
    std::vector<std::string> domain_ids;
    std::vector<std::string> symbol_ids;
    std::vector<std::string> clause_ids;
    std::vector<std::string> evidence;
    Disposition disposition = Disposition::None;
};

// Request approval for a split, merge, boundary or hierarchy change.
struct SemanticDomainProposal {
    enum class Kind { Split, Merge, Boundary, Hierarchy };
    static constexpr std::string_view kRequiresGate = "gate-c";
    std::string proposal_id;
    Kind kind{};
    std::vector<std::string> affected_domain_ids;
    std::vector<std::string> affected_symbol_ids;
    std::vector<std::string> affected_clause_ids;
    std::vector<std::string> evidence;
    std::vector<std::string> unresolved_questions;
    std::string source_revision;
    std::string analysis_snapshot_id;
    std::optional<std::string> expected_head;
};

// Document a possible missing domain with alternatives and counterevidence.
struct CodeGapProposal {
    enum class Kind { EmergentDomain, SpecGap };
    struct Candidate {
        std::string domain_id;
        std::vector<std::string> supporting;
        std::vector<std::string> counter_evidence;
    };
    static constexpr std::string_view kRequiresGate = "gate-a";
    std::string proposal_id;
    Kind kind{};
    std::vector<std::string> symbol_ids;
    std::vector<std::string> source_anchors;
    double cohesion = 0;
    double coupling = 0;
    std::vector<Candidate> existing_domain_candidates;
    std::string provisional_purpose;
    DomainBoundary provisional_boundary;
    std::string required_spec_draft;
    std::vector<std::string> unresolved_questions;
};

} // namespace anatomia::knowledge
