#pragma once

#include "knowledge/application/port.hpp"
#include "knowledge/domain/drift.hpp"
#include "knowledge/domain/gate_a.hpp"
#include "knowledge/domain/gate_b.hpp"
#include "knowledge/domain/gate_c.hpp"
#include "knowledge/domain/organization_view.hpp"
#include "knowledge/domain/review_notes.hpp"
#include "knowledge/domain_correspondence/types.hpp"
#include "knowledge/error.hpp"

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::knowledge {

// Spec-derived candidates bound to the revision and head used for analysis.
struct SpecProposals : SemanticProposalContext {
    std::vector<DomainProposal> proposals;
};

// Pair an ownership recommendation with the revisions needed for approval.
struct AssignmentProposal {
    DomainAssignmentAction action;
    std::optional<std::string> expected_head;
    std::string code_revision;
};

// Bundle drift findings and proposed responses for one source snapshot.
struct ReconciliationProposals : SemanticProposalContext {
    std::vector<DomainDriftFinding> findings;
    std::vector<SemanticDomainProposal> proposals;
};

// Keep valid proposals and rejection reasons indexed to the incoming notes.
struct ReviewNoteProposals : SemanticProposalContext {
    struct Rejection {
        std::size_t index = 0;
        std::optional<std::string> review_ref;
        std::string reason;
    };
    std::vector<DomainReviewNoteProposal> proposals;
    std::vector<Rejection> rejected;
};

// Coordinate domain review and approval against the project's knowledge log.
class DomainKnowledgeApplication {
public:
    // Resolve and validate the write root before constructing the application.
    [[nodiscard]] static KnowledgeResult<DomainKnowledgeApplication> create(
        KnowledgeProjectPort port);

    // The three borrowed paths remain valid while the caller keeps this application alive and
    // unmoved.
    [[nodiscard]] const std::string& write_root() const& noexcept;
    [[nodiscard]] const std::string& knowledge_log_path() const& noexcept;
    [[nodiscard]] const std::string& domain_root() const& noexcept;
    // Combine recorded ownership with the symbols found by current analysis.
    [[nodiscard]] KnowledgeResult<DomainOrganizationView> query() const;
    // Read the links among program layers, business domains and spec clauses.
    [[nodiscard]] KnowledgeResult<DomainCorrespondenceQuery> correspondence() const;
    // Draft candidates from the project's current specification clauses.
    [[nodiscard]] KnowledgeResult<SpecProposals> propose_from_spec() const;
    // Resolve a code anchor and assess the proposed owning domain.
    [[nodiscard]] KnowledgeResult<AssignmentProposal> propose_assignment(
        std::string_view anchor_id, std::string_view domain_id) const;
    // Classify the supplied drift evidence and draft semantic changes.
    [[nodiscard]] KnowledgeResult<ReconciliationProposals> propose_reconciliation(
        std::span<const DomainDriftInput> inputs) const;
    // Validate notes individually so rejected entries remain visible to reviewers.
    [[nodiscard]] KnowledgeResult<ReviewNoteProposals> propose_from_review_notes(
        std::span<const DomainReviewNoteInput> notes) const;
    // Check notes as an adapter received them, keeping the diagnostics for wrong field types.
    [[nodiscard]] KnowledgeResult<ReviewNoteProposals> propose_from_review_notes(
        const Json& notes) const;
    // Approve domain definitions against the project's current revisions.
    [[nodiscard]] KnowledgeResult<GateApplyResult> gate_a(const GateAApproval& body);
    // Apply approved code ownership changes and refresh residual analysis.
    [[nodiscard]] KnowledgeResult<GateBResult> gate_b(const GateBApproval& body);
    // Apply a reviewed semantic change to both documents and graph.
    [[nodiscard]] KnowledgeResult<GateCResult> gate_c(const GateCApproval& body);
    // Replay the log, treating a missing file as an empty graph.
    [[nodiscard]] KnowledgeResult<KnowledgeGraph> state() const;

private:
    DomainKnowledgeApplication(KnowledgeProjectPort port, std::string write_root,
                               std::string knowledge_log_path, std::string domain_root);
    KnowledgeProjectPort port_;
    std::string write_root_;
    std::string knowledge_log_path_;
    std::string domain_root_;
};

} // namespace anatomia::knowledge
