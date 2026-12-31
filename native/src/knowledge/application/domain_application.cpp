#include "knowledge/application/domain_application.hpp"

#include "core/analyze.hpp"
#include "knowledge/code_symbol.hpp"
#include "knowledge/domain/assignments.hpp"
#include "knowledge/domain/spec_proposals.hpp"
#include "knowledge/domain_correspondence/derive.hpp"
#include "knowledge/inspection.hpp"
#include "knowledge/sync.hpp"

#include <lapilli/fs.hpp>

#include <algorithm>

namespace anatomia::knowledge {
namespace {
using App = DomainKnowledgeApplication;
using Port = KnowledgeProjectPort;
KnowledgeResult<SemanticProposalContext> revisions(const Port& port) {
    const auto fingerprint = port.fingerprint();
    if (!fingerprint) return Unexpected{fingerprint.error()};
    return SemanticProposalContext{"sha256:" + *fingerprint, "analysis:" + *fingerprint, {}};
}
KnowledgeResult<Json> residual(const Port& port) {
    const auto ctx = port.refresh();
    if (!ctx) return Unexpected{ctx.error()};
    if (!*ctx) return detail::knowledge_failure(KnowledgeError::Analysis, "no refreshed context");
    const auto& clauses = (*ctx)->spec_clauses;
    return Json{{"clauses", clauses ? clauses->size() : 0},
                {"codeSymbols", (*ctx)->graph.all_nodes().size()}};
}
KnowledgeResult<AnalyzedCodeSymbolEvidence> describe(const project::Project& project,
                                                     const CodeNode& node,
                                                     const std::string& revision) {
    return describe_code_symbol(project.id, project.root_path,
                                {node.id, node.name, {}, node.signature_shape, node.source_range},
                                revision);
}
KnowledgeResult<std::shared_ptr<const core::AnalysisContext>> analysis(const Port& port) {
    auto ctx = port.context();
    if (ctx && !*ctx)
        return detail::knowledge_failure(KnowledgeError::Analysis, "no analysis context");
    return ctx;
}
KnowledgeStatus resolve_outputs(const std::string& root, std::vector<SemanticOkfWrite>& files) {
    const auto base = std::filesystem::absolute(lapilli::fs::from_utf8(root)).lexically_normal();
    for (auto& file : files) {
        if (file.path.empty())
            return detail::knowledge_failure(KnowledgeError::InvalidInput,
                                             "okfWrites entries require a path");
        const auto path = (base / lapilli::fs::from_utf8(file.path)).lexically_normal();
        const auto rel = path.lexically_relative(base);
        if (rel.empty() || rel == "." || *rel.begin() == "..")
            return detail::knowledge_failure(
                KnowledgeError::InvalidInput,
                "semantic OKF path escapes knowledgeWriteRoot: " + file.path);
        file.path = lapilli::fs::to_utf8(path);
    }
    return std::monostate{};
}
} // namespace
DomainKnowledgeApplication::DomainKnowledgeApplication(Port port, std::string root, std::string log,
                                                       std::string domain)
    : port_(std::move(port)),
      write_root_(std::move(root)),
      knowledge_log_path_(std::move(log)),
      domain_root_(std::move(domain)) {}
KnowledgeResult<App> App::create(Port port) {
    if (!port.project || !port.fingerprint || !port.context || !port.refresh)
        return detail::knowledge_failure(KnowledgeError::InvalidInput,
                                         "incomplete knowledge project port");
    const auto paths = detail::inspection_paths(*port.project, "domain");
    if (!paths) return Unexpected{paths.error()};
    return App{std::move(port), paths->write_root, paths->log,
               detail::artifact_path(paths->write_root, "data/domains")};
}
const std::string& App::write_root() const& noexcept { return write_root_; }
const std::string& App::knowledge_log_path() const& noexcept { return knowledge_log_path_; }
const std::string& App::domain_root() const& noexcept { return domain_root_; }
KnowledgeResult<KnowledgeGraph> App::state() const {
    try {
        return detail::read_local_state(knowledge_log_path_);
    } catch (const std::exception& ex) {
        return detail::knowledge_failure(KnowledgeError::Io, ex.what());
    }
}
KnowledgeResult<DomainOrganizationView> App::query() const {
    const auto ctx = analysis(port_);
    if (!ctx) return Unexpected{ctx.error()};
    const auto revision = revisions(port_);
    if (!revision) return Unexpected{revision.error()};
    std::vector<AnalyzedCodeSymbol> symbols;
    for (const auto& node : (*ctx)->graph.all_nodes()) {
        const auto symbol = describe(*port_.project, node, revision->source_revision);
        if (!symbol) return Unexpected{symbol.error()};
        symbols.push_back({symbol->symbol_id,
                           symbol->anchor_id,
                           symbol->qualified_name,
                           symbol->source_path,
                           {symbol->start_line, symbol->end_line}});
    }
    const auto graph = state();
    if (!graph) return Unexpected{graph.error()};
    return build_domain_organization_view(*graph, symbols);
}
KnowledgeResult<DomainCorrespondenceQuery> App::correspondence() const {
    const auto graph = state();
    if (!graph) return Unexpected{graph.error()};
    return derive_domain_correspondence(*graph);
}
KnowledgeResult<SpecProposals> App::propose_from_spec() const {
    const auto ctx = analysis(port_);
    if (!ctx) return Unexpected{ctx.error()};
    auto revision = revisions(port_);
    if (!revision) return Unexpected{revision.error()};
    const auto graph = state();
    if (!graph) return Unexpected{graph.error()};
    revision->expected_head = graph->head;
    auto proposals = propose_domains_from_spec(
        {port_.project->id, (*ctx)->spec_clauses.value_or(std::vector<SpecClause>{}),
         revision->source_revision, revision->analysis_snapshot_id, graph->head});
    if (!proposals) return Unexpected{proposals.error()};
    return SpecProposals{std::move(*revision), std::move(*proposals)};
}
KnowledgeResult<AssignmentProposal> App::propose_assignment(std::string_view anchor,
                                                            std::string_view domain) const {
    const auto ctx = analysis(port_);
    if (!ctx) return Unexpected{ctx.error()};
    const auto nodes = (*ctx)->graph.all_nodes();
    const auto node =
        std::ranges::find_if(nodes, [&](const auto& n) { return n.id.value == anchor; });
    if (node == nodes.end())
        return detail::knowledge_failure(KnowledgeError::Missing,
                                         "unknown code anchor " + std::string{anchor});
    const auto revision = revisions(port_);
    if (!revision) return Unexpected{revision.error()};
    const auto graph = state();
    if (!graph) return Unexpected{graph.error()};
    const auto symbol = describe(*port_.project, *node, revision->source_revision);
    if (!symbol) return Unexpected{symbol.error()};
    std::optional<std::string_view> before;
    for (const auto& [id, edge] : graph->edges)
        if (edge.kind == KnowledgeEdgeKind::DomainOwnsCode && edge.to == symbol->symbol_id) {
            before = edge.from;
            break;
        }
    const DomainAssignmentCandidate candidate{
        std::string{domain},
        {{AssignmentEvidenceKind::ExplicitAnnotation,
          "human selection in domain organization review", 1, node->id.value}}};
    auto action = analyze_code_assignment(*symbol, std::span{&candidate, 1}, before,
                                          revision->analysis_snapshot_id, graph->head);
    if (!action) return Unexpected{action.error()};
    return AssignmentProposal{std::move(*action), graph->head, revision->source_revision};
}
KnowledgeResult<ReconciliationProposals> App::propose_reconciliation(
    std::span<const DomainDriftInput> inputs) const {
    auto revision = revisions(port_);
    if (!revision) return Unexpected{revision.error()};
    const auto graph = state();
    if (!graph) return Unexpected{graph.error()};
    revision->expected_head = graph->head;
    std::vector<DomainDriftFinding> all;
    for (const auto& input : inputs) {
        auto rows = classify_domain_drift(input);
        all.insert(all.end(), rows.begin(), rows.end());
    }
    auto proposals = propose_semantic_domain_changes(all, *revision);
    if (!proposals) return Unexpected{proposals.error()};
    return ReconciliationProposals{std::move(*revision), std::move(all), std::move(*proposals)};
}
namespace {
// Share one pass over typed notes and notes which are still JSON.
template <class Notes, class Reference>
KnowledgeResult<ReviewNoteProposals> review(const Port& port, const KnowledgeGraph& graph,
                                            const Notes& notes, Reference reference) {
    auto revision = revisions(port);
    if (!revision) return Unexpected{revision.error()};
    revision->expected_head = graph.head;
    lapilli::OrderedSet<std::string> known;
    for (const auto& [id, node] : graph.nodes)
        if (node.kind == KnowledgeNodeKind::Domain) known.add(id);
    std::vector<AcceptedReviewNote> accepted;
    std::vector<ReviewNoteProposals::Rejection> rejected;
    std::size_t index = 0;
    for (const auto& note : notes) {
        const auto checked = validate_review_note(note, known);
        if (const auto* valid = std::get_if<AcceptedReviewNote>(&checked))
            accepted.push_back(*valid);
        else
            rejected.push_back(
                {index, reference(note), std::get<RejectedReviewNote>(checked).reason});
        ++index;
    }
    auto proposals = propose_from_review_notes(accepted, *revision);
    if (!proposals) return Unexpected{proposals.error()};
    return ReviewNoteProposals{std::move(*revision), std::move(*proposals), std::move(rejected)};
}
} // namespace
KnowledgeResult<ReviewNoteProposals> App::propose_from_review_notes(
    std::span<const DomainReviewNoteInput> notes) const {
    const auto graph = state();
    if (!graph) return Unexpected{graph.error()};
    return review(port_, *graph, notes, [](const DomainReviewNoteInput& note) {
        return std::optional<std::string>{note.review_ref};
    });
}
KnowledgeResult<ReviewNoteProposals> App::propose_from_review_notes(const Json& notes) const {
    const auto graph = state();
    if (!graph) return Unexpected{graph.error()};
    for (const auto& note : notes)
        if (note.is_null())
            return detail::knowledge_failure(KnowledgeError::InvalidInput,
                                             "Cannot read properties of null (reading 'domainId')");
    return review(port_, *graph, notes, [](const Json& note) -> std::optional<std::string> {
        if (!note.is_object() || !note.contains("reviewRef") || !note.at("reviewRef").is_string())
            return std::nullopt;
        return note.at("reviewRef").get<std::string>();
    });
}
KnowledgeResult<GateApplyResult> App::gate_a(const GateAApproval& body) {
    const auto revision = revisions(port_);
    if (!revision) return Unexpected{revision.error()};
    GateARequest request;
    static_cast<GateAApproval&>(request) = body;
    request.repo_root = port_.project->root_path;
    request.service = port_.project->id;
    request.domain_root = domain_root_;
    request.knowledge_log_path = knowledge_log_path_;
    request.source_revision = revision->source_revision;
    request.analysis_snapshot_id = revision->analysis_snapshot_id;
    return apply_gate_a(request);
}
KnowledgeResult<GateBResult> App::gate_b(const GateBApproval& body) {
    const auto revision = revisions(port_);
    if (!revision) return Unexpected{revision.error()};
    GateBRequest request;
    static_cast<GateBApproval&>(request) = body;
    request.repo_root = port_.project->root_path;
    request.knowledge_log_path = knowledge_log_path_;
    request.analysis_snapshot_id = revision->analysis_snapshot_id;
    request.residual_analysis = [this] { return residual(port_); };
    return apply_gate_b(request);
}
KnowledgeResult<GateCResult> App::gate_c(const GateCApproval& body) {
    GateCRequest request;
    static_cast<GateCApproval&>(request) = body;
    const auto checked = resolve_outputs(write_root_, request.okf_writes);
    if (!checked) return Unexpected{checked.error()};
    const auto revision = revisions(port_);
    if (!revision) return Unexpected{revision.error()};
    request.repo_root = port_.project->root_path;
    request.workflow_root = write_root_;
    request.knowledge_log_path = knowledge_log_path_;
    request.source_revision = revision->source_revision;
    request.analysis_snapshot_id = revision->analysis_snapshot_id;
    request.residual_analysis = [this] { return residual(port_); };
    return apply_gate_c(request);
}
} // namespace anatomia::knowledge
