#include "knowledge/domain/gate_a.hpp"

#include "knowledge/domain/domain_okf.hpp"
#include "knowledge/domain/gates.hpp"
#include "knowledge/domain/hierarchy.hpp"
#include "knowledge/inspection.hpp"

#include <algorithm>
#include <set>

namespace anatomia::knowledge {
namespace {
using Domains = std::vector<ApprovedDomain>;
using Writes = std::vector<SemanticOkfWrite>;
using Operations = std::vector<KnowledgeOperation>;

Json nullable(const std::optional<std::string>& value) {
    return value ? Json(*value) : Json(nullptr);
}
Json boundary(const DomainBoundary& scope) {
    return {{"inScope", scope.in_scope}, {"outOfScope", scope.out_of_scope}};
}
// The approval fingerprint hashes JSON.stringify in authored proposal order.
Json proposal_record(const DomainProposal& p) {
    Json row = {{"proposalId", p.proposal_id},
                {"candidateId", p.candidate_id},
                {"name", p.name},
                {"purpose", p.purpose},
                {"responsibilities", p.responsibilities},
                {"boundary", boundary(p.boundary)},
                {"assignable", p.assignable}};
    if (p.ux_critical) row["uxCritical"] = *p.ux_critical;
    row["sourceClauseIds"] = p.source_clause_ids;
    row["sourceRevision"] = p.source_revision;
    row["analysisSnapshotId"] = p.analysis_snapshot_id;
    row["expectedHead"] = nullable(p.expected_head);
    row["expectedDomainContentHash"] = nullable(p.expected_domain_content_hash);
    row["parentCandidateId"] = nullable(p.parent_candidate_id);
    row["assumptions"] = p.assumptions;
    row["unresolvedQuestions"] = p.unresolved_questions;
    Json evidence = {
        {"deterministic", Json::array()}, {"llm", Json::array()}, {"human", Json::array()}};
    for (const auto& item : p.evidence.deterministic)
        evidence["deterministic"].push_back(
            {{"clauseId", item.clause_id}, {"reason", item.reason}});
    for (const auto& item : p.evidence.llm)
        evidence["llm"].push_back(
            {{"field", item.field}, {"value", item.value}, {"confidence", item.confidence}});
    for (const auto& item : p.evidence.human)
        evidence["human"].push_back(
            {{"field", item.field}, {"value", item.value}, {"reviewRef", item.review_ref}});
    row["evidence"] = std::move(evidence);
    return row;
}
ApprovedDomain approve(const DomainProposal& p) {
    const auto hash = detail::sha256_digest(lapilli::json::stringify(proposal_record(p)));
    return {p.candidate_id,     p.name,     p.purpose,
            p.responsibilities, p.boundary, p.assignable,
            p.ux_critical,      {},         {p.source_revision, hash, {}, {}}};
}
KnowledgeNode domain_record(const ApprovedDomain& d) {
    Json data = {{"id", d.id},
                 {"name", d.name},
                 {"purpose", d.purpose},
                 {"responsibilities", d.responsibilities},
                 {"boundary", boundary(d.boundary)},
                 {"assignable", d.assignable},
                 {"aliases", d.aliases},
                 {"revision",
                  {{"sourceRevision", d.revision.source_revision},
                   {"contentFingerprint", d.revision.content_fingerprint}}}};
    if (d.ux_critical) data["uxCritical"] = *d.ux_critical;
    return {d.id, KnowledgeNodeKind::Domain, d.aliases, d.revision, std::move(data)};
}
Operations approval_operations(const GateARequest& request, const Domains& domains) {
    Operations operations;
    for (const auto& domain : domains) operations.emplace_back(UpsertNode{domain_record(domain)});
    std::set<std::string> seen;
    const RevisionEvidence revision{request.source_revision, request.source_revision, {}, {}};
    for (const auto& p : request.proposals)
        for (const auto& id : p.source_clause_ids)
            if (seen.insert(id).second)
                operations.emplace_back(
                    UpsertNode{{id, KnowledgeNodeKind::SpecClause, {}, revision, {}}});
    for (const auto& p : request.proposals)
        for (const auto& id : p.source_clause_ids)
            operations.emplace_back(UpsertEdge{{"domain-owns-spec:" + p.candidate_id + "->" + id,
                                                KnowledgeEdgeKind::DomainOwnsSpec, p.candidate_id,
                                                id, Json{{"proposalId", p.proposal_id}}}});
    for (const auto& e : request.hierarchy)
        operations.emplace_back(UpsertEdge{{"subdomain-of:" + e.child_id + "->" + e.parent_id,
                                            KnowledgeEdgeKind::SubdomainOf,
                                            e.child_id,
                                            e.parent_id,
                                            {}}});
    return operations;
}
Domains logged_domains(const KnowledgeGraph& state, const Domains& restated) {
    Domains existing;
    for (const auto& [id, node] : state.nodes) {
        if (node.kind != KnowledgeNodeKind::Domain ||
            std::ranges::find(restated, id, &ApprovedDomain::id) != restated.end())
            continue;
        // Hierarchy validation uses identity, revision and assignability only.
        ApprovedDomain domain;
        domain.id = id;
        domain.revision = node.revision;
        if (node.aliases) domain.aliases = *node.aliases;
        domain.assignable = !node.data || !node.data->contains("assignable") ||
                            node.data->at("assignable") != false;
        existing.push_back(std::move(domain));
    }
    return existing;
}
KnowledgeResult<GateApplyResult> commit_domains(const GateARequest& request, const Domains& domains,
                                                const Writes& files) {
    const auto state = detail::gate_state(request.knowledge_log_path, request.expected_head, "A");
    if (!state) return Unexpected{state.error()};
    auto all =
        request.existing_domains ? *request.existing_domains : logged_domains(*state, domains);
    all.insert(all.end(), domains.begin(), domains.end());
    const auto valid = validate_domain_hierarchy(all, request.hierarchy);
    if (!valid) return Unexpected{valid.error()};
    const auto checked = detail::check_okf_writes(files, "domain");
    if (!checked) return Unexpected{checked.error()};
    std::vector<std::string> ids;
    for (const auto& p : request.proposals) ids.push_back(p.proposal_id);
    auto draft = detail::approval_draft("a", std::move(ids), request.analysis_snapshot_id,
                                        request.source_revision, request.review_ref);
    draft.operations = approval_operations(request, domains);
    auto tx =
        detail::write_approved(files, request.knowledge_log_path, draft, request.expected_head);
    if (!tx) return Unexpected{tx.error()};
    GateApplyResult result{
        std::move(*tx), detail::projection_stale(request.rebuild_projections), {}};
    for (const auto& file : files) result.written_domain_files.push_back(file.path);
    return result;
}
} // namespace

KnowledgeResult<GateApplyResult> apply_gate_a(const GateARequest& request) noexcept {
    try {
        if (!request.confirm_apply)
            return detail::knowledge_failure(KnowledgeError::InvalidInput,
                                             "Gate A requires confirmApply=true");
        if (request.proposals.empty())
            return detail::knowledge_failure(KnowledgeError::InvalidInput,
                                             "Gate A requires at least one proposal");
        for (const auto& p : request.proposals) {
            const auto prefix = "stale proposal " + p.proposal_id + ": ";
            if (p.source_revision != request.source_revision)
                return detail::knowledge_failure(KnowledgeError::StaleRevision,
                                                 prefix + "source revision changed");
            if (p.analysis_snapshot_id != request.analysis_snapshot_id)
                return detail::knowledge_failure(KnowledgeError::StaleRevision,
                                                 prefix + "analysis snapshot changed");
            if (p.expected_head != request.expected_head)
                return detail::knowledge_failure(KnowledgeError::StaleRevision,
                                                 prefix + "expected head changed");
        }
        Domains domains;
        Writes files;
        for (const auto& p : request.proposals) {
            auto domain = approve(p);
            const auto name = domain_okf_file_name(domain.id);
            if (!name) return Unexpected{name.error()};
            auto text = render_domain_okf(domain, request.hierarchy, request.service);
            if (!text) return Unexpected{text.error()};
            const auto first =
                std::ranges::find(request.proposals, domain.id, &DomainProposal::candidate_id);
            files.push_back({detail::artifact_path(request.domain_root, *name), std::move(*text),
                             first->expected_domain_content_hash});
            domains.push_back(std::move(domain));
        }
        return detail::locked_write<GateApplyResult>(request.repo_root, request.domain_root, [&] {
            return commit_domains(request, domains, files);
        });
    } catch (const std::exception& ex) {
        return detail::knowledge_failure(KnowledgeError::Io, ex.what());
    }
}
} // namespace anatomia::knowledge
