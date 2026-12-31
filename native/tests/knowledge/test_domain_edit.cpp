#include "derive_cases.hpp"
#include "knowledge/domain/domain_okf.hpp"
#include "knowledge/domain/hierarchy.hpp"
#include "knowledge/domain/review_notes.hpp"

#include <array>

namespace anatomia::knowledge {
namespace {
using Strings = std::vector<std::string>;
ApprovedDomain approved_domain() {
    ApprovedDomain domain;
    domain.id = "domain:demo/料金 1";
    domain.name = "Original";
    domain.purpose = "Before";
    domain.boundary.in_scope = {"料金"};
    domain.assignable = true;
    domain.ux_critical = true;
    domain.revision = {"rev", "digest", {}, {}};
    return domain;
}

constexpr auto kDomainOkf =
    "preserve identity and unedited fields while writing normalized domain OKF";
LAPILLI_TEST(kDomainOkf) {
    const auto row = cases::derive_fixture().at("domains");
    const auto domain = approved_domain();
    DomainPatch patch;
    patch.name = "Cafe\u0301";
    patch.purpose = "First\r\nSecond\rThird";
    patch.responsibilities = Strings{"\"見積\"", "Cafe\u0301"};
    patch.ux_critical = false;
    const auto edited = edit_domain(domain, patch).value();
    LAPILLI_CHECK(edited.ux_critical.has_value() && !*edited.ux_critical);
    LAPILLI_CHECK(domain.ux_critical.value() && domain.name == "Original");
    LAPILLI_CHECK_EQ(edited.id, domain.id);
    LAPILLI_CHECK_EQ(edited.name, cases::field(row.at("edited"), "name"));
    LAPILLI_CHECK_EQ(edited.revision.content_fingerprint, domain.revision.content_fingerprint);
    const std::array parents = {DomainHierarchyEdge{edited.id, "domain:demo/parent"}};
    const auto content = render_domain_okf(edited, parents, "Demo").value();
    const auto file = domain_okf_file_name(edited.id).value();
    const auto digest = content_hash(content).value();
    LAPILLI_CHECK_EQ(content, cases::field(row, "content"));
    LAPILLI_CHECK_EQ(file, cases::field(row, "file"));
    LAPILLI_CHECK_EQ(digest, cases::field(row, "digest"));
    const std::array binary = {std::byte{0}, std::byte{255}, std::byte{1}};
    const auto hash = content_hash(binary).value();
    LAPILLI_CHECK_EQ(hash, cases::field(row, "binary"));
    patch.id = "wrong";
    const auto invalid = edit_domain(domain, patch);
    LAPILLI_CHECK(!invalid);
    LAPILLI_CHECK_EQ(invalid.error().message, row.at("errors").at(0).get<std::string>());
}

constexpr auto kDomainHierarchy =
    "reject aggregate owners, unknown assignments and cycles with Node diagnostics";
LAPILLI_TEST(kDomainHierarchy) {
    const auto errors = cases::derive_fixture().at("domains").at("errors");
    const auto domain = approved_domain();
    auto parent = domain;
    parent.id = "domain:demo/parent";
    parent.assignable = false;
    const std::array domains = {domain, parent};
    std::vector<DomainHierarchyEdge> edges = {{domain.id, parent.id}};
    LAPILLI_CHECK(validate_domain_hierarchy(domains, edges, Strings{domain.id}).has_value());
    const auto aggregate = validate_domain_hierarchy(domains, edges, Strings{parent.id});
    LAPILLI_CHECK(!aggregate);
    LAPILLI_CHECK_EQ(aggregate.error().message, errors.at(1).get<std::string>());
    const auto missing = validate_domain_hierarchy(domains, edges, Strings{"missing"});
    LAPILLI_CHECK(!missing);
    LAPILLI_CHECK_EQ(missing.error().message, errors.at(2).get<std::string>());
    edges.push_back({parent.id, domain.id});
    const auto cycle = validate_domain_hierarchy(domains, edges);
    LAPILLI_CHECK(!cycle);
    LAPILLI_CHECK_EQ(cycle.error().message, errors.at(3).get<std::string>());
}

constexpr auto kReviewNotes =
    "preserve human evidence and scope for review without applying proposals";
LAPILLI_TEST(kReviewNotes) {
    const auto row = cases::derive_fixture().at("domains");
    const lapilli::OrderedSet<std::string> known{approved_domain().id};
    std::vector<AcceptedReviewNote> notes;
    for (std::size_t i = 0; i < row.at("samples").size(); ++i) {
        const auto result = validate_review_note(row.at("samples").at(i), known);
        const auto& reference = row.at("validation").at(i);
        LAPILLI_CHECK_EQ(std::holds_alternative<AcceptedReviewNote>(result),
                         reference.at("ok").get<bool>());
        if (const auto* accepted = std::get_if<AcceptedReviewNote>(&result))
            notes.push_back(*accepted);
        else
            LAPILLI_CHECK_EQ(std::get<RejectedReviewNote>(result).reason,
                             cases::field(reference, "reason"));
    }
    const auto proposals = propose_from_review_notes(notes, {"rev", "snapshot", {}}).value();
    LAPILLI_CHECK_EQ(proposals.size(), row.at("proposals").size());
    for (std::size_t i = 0; i < proposals.size(); ++i) {
        const auto& proposal = proposals.at(i);
        const auto& expected = row.at("proposals").at(i);
        LAPILLI_CHECK_EQ(proposal.proposal_id, cases::field(expected, "proposalId"));
        LAPILLI_CHECK_EQ(proposal.note, cases::field(expected, "note"));
        LAPILLI_CHECK_EQ(proposal.evidence.human.at(0).value, proposal.note);
        LAPILLI_CHECK_EQ(proposal.evidence.human.at(0).review_ref,
                         cases::field(expected, "reviewRef"));
        LAPILLI_CHECK_EQ(proposal.analysis_snapshot_id,
                         cases::field(expected, "analysisSnapshotId"));
        LAPILLI_CHECK_EQ(DomainReviewNoteProposal::kRequiresGate,
                         cases::field(expected, "requiresGate"));
        LAPILLI_CHECK(proposal.affected_domain_ids ==
                      expected.at("affectedDomainIds").get<Strings>());
        LAPILLI_CHECK(proposal.unresolved_questions ==
                      expected.at("unresolvedQuestions").get<Strings>());
    }
    DomainReviewNoteInput input{};
    input.review_ref = "review";
    for (std::size_t i = 0; i < 2000; ++i) input.note += "🌏";
    LAPILLI_CHECK(std::holds_alternative<AcceptedReviewNote>(validate_review_note(input, known)));
    input.note += "a";
    LAPILLI_CHECK(std::holds_alternative<RejectedReviewNote>(validate_review_note(input, known)));
}
} // namespace
} // namespace anatomia::knowledge
