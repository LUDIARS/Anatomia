#include "web_cache/json.hpp"

#include "common/json_records.hpp"
#include "web/export/document.hpp"

#include <array>
#include <utility>

namespace anatomia::web_cache {
namespace {
using review::RefactoringAction;
using review::RefactoringSignalRule;

constexpr std::array<std::string_view, 5> kRules{"misfit", "low-cohesion", "layer-violation",
                                                 "cycle", "structural-dup"};
constexpr std::array<std::string_view, 5> kActions{"move", "split-module", "break-cycle", "dedupe",
                                                   "layer-fix"};
constexpr std::array<std::string_view, 8> kEntryClasses{
    "process",   "http-route",          "cli-command", "event-handler",
    "scheduled", "framework-lifecycle", "screen",      "explicit"};
constexpr std::array<std::string_view, 9> kDetectors{
    "explicit-config", "explicit-annotation", "process-main",
    "http-route",      "cli-command",         "event-handler",
    "scheduled",       "framework-lifecycle", "screen"};
constexpr std::array<std::string_view, 3> kDiagnostics{"max-depth", "no-entry-detected",
                                                       "config-invalid"};

template <std::size_t N, class Enum>
std::string_view name(const std::array<std::string_view, N>& names, Enum value) {
    return names.at(static_cast<std::size_t>(value));
}
template <std::size_t N, class Enum>
Json names_of(const std::array<std::string_view, N>& names, const std::vector<Enum>& values) {
    auto list = Json::array();
    for (const auto value : values) list.push_back(name(names, value));
    return list;
}

Json encode(const knowledge::DomainCorrespondenceEvidence& evidence) {
    return {{"codeSymbols", web_cache::encode(evidence.code_symbols)},
            {"specClauses", web_cache::encode(evidence.spec_clauses)}};
}
Json encode(const knowledge::ProgramToBusinessCorrespondence& link) {
    return {{"businessDomainId", link.business_domain_id},
            {"weight", link.weight},
            {"evidence", encode(link.evidence)}};
}
Json encode(const knowledge::BusinessToProgramCorrespondence& link) {
    return {{"programDomainId", link.program_domain_id},
            {"weight", link.weight},
            {"evidence", encode(link.evidence)}};
}

template <class T>
Json rows(const std::vector<T>& values) {
    auto list = Json::array();
    for (const auto& value : values) list.push_back(encode(value));
    return list;
}

Json encode(const BusinessDomain::SpecRef& ref) {
    return {{"id", ref.id},
            {"heading", ref.heading},
            {"excerpt", ref.excerpt},
            {"file", ref.file},
            {"line", nullable(ref.line)}};
}
Json encode(const BusinessDomain::Program& program) {
    return {{"programDomainId", program.program_domain_id},
            {"weight", program.weight},
            {"codeSymbols", web_cache::encode(program.code_symbols)}};
}
Json encode(const BusinessDomainRelation& relation) {
    return {{"from", relation.from},
            {"to", relation.to},
            {"relation", relation.relation},
            {"rationale", relation.rationale}};
}
Json encode(const BusinessDomain& domain) {
    return {{"id", domain.id},
            {"name", domain.name},
            {"purpose", domain.purpose},
            {"boundary",
             {{"inScope", domain.boundary.in_scope}, {"outOfScope", domain.boundary.out_of_scope}}},
            {"status", domain.status},
            {"parentId", nullable(domain.parent_id)},
            {"childIds", domain.child_ids},
            {"specRefs", rows(domain.spec_refs)},
            {"programDomains", rows(domain.program_domains)},
            {"relatedSceneIds", domain.related_scene_ids},
            {"relatedDomainIds", domain.related_domain_ids},
            {"uxCritical", domain.ux_critical}};
}
Json encode(const BusinessDomainView::Unlinked& unlinked) {
    return {{"programDomainId", unlinked.program_domain_id},
            {"codeSymbolCount", unlinked.code_symbol_count},
            {"codeSymbols", web_cache::encode(unlinked.code_symbols)}};
}

Json encode(const ModuleDependency& dependency) {
    return {{"fromModuleId", dependency.from_module_id},
            {"toModuleId", dependency.to_module_id},
            {"weight", dependency.weight}};
}
Json encode(const ProgramDomainDetail::Module& module) {
    return {{"moduleId", module.module_id},
            {"cohesion", nullable(module.cohesion)},
            {"misfitCount", module.misfit_count}};
}
Json encode(const ProgramDomainDetail& domain) {
    return {{"id", domain.id},
            {"layer", domain.layer},
            {"moduleIds", domain.module_ids},
            {"codeSymbolIds", domain.code_symbol_ids},
            {"cohesion", nullable(domain.cohesion)},
            {"modularity", domain.modularity},
            {"misfitCount", domain.misfit_count},
            {"modules", rows(domain.modules)},
            {"moduleDependencies", rows(domain.module_dependencies)},
            {"businessDomains", rows(domain.business_domains)},
            {"unlinkedCodeSymbolCount", domain.unlinked_code_symbol_count},
            {"unlinkedCodeSymbols", web_cache::encode(domain.unlinked_code_symbols)}};
}
Json encode(const ProgramDomainView::Layer& layer) {
    return {{"layer", layer.layer}, {"domains", rows(layer.domains)}};
}
Json encode(const ProgramDomainView::Diagnostic& diagnostic) {
    return {{"kind", "unclassified"},
            {"moduleId", diagnostic.module_id},
            {"symbolIds", diagnostic.symbol_ids},
            {"reason", "no-layer-rule"}};
}
Json encode(const ProgramDomainView::Dependency& dependency) {
    return {{"from", dependency.from},
            {"to", dependency.to},
            {"weight", dependency.weight},
            {"layerViolation", dependency.layer_violation},
            {"modules", rows(dependency.modules)}};
}
Json encode(const review::RefactoringLocation& target) {
    return {{"stableId", target.stable_id}, {"file", target.file}, {"line", target.line}};
}
Json encode(const review::RefactoringProposal& proposal) {
    Json row = {{"rule", name(kRules, proposal.rule)},
                {"action", name(kActions, proposal.action)},
                {"targets", rows(proposal.targets)},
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
    if (proposal.task) {
        const bool open = proposal.task->status == review::RefactoringProposal::Task::Status::Open;
        row["task"] = {{"id", proposal.task->id}, {"status", open ? "open" : "done"}};
    }
    return row;
}
} // namespace

Json encode(const SourceRef& ref) {
    return {{"id", ref.id}, {"file", ref.file}, {"line", nullable(ref.line)}};
}

Json encode(const knowledge::DomainCorrespondenceQuery& query) {
    auto programs = Json::array();
    for (const auto& row : query.program_domains)
        programs.push_back({{"programDomainId", row.program_domain_id},
                            {"businessDomains", rows(row.business_domains)},
                            {"unlinkedCodeSymbols", web_cache::encode(row.unlinked_code_symbols)},
                            {"unlinkedCodeSymbolCount", row.unlinked_code_symbol_count}});
    auto businesses = Json::array();
    for (const auto& row : query.business_domains)
        businesses.push_back({{"businessDomainId", row.business_domain_id},
                              {"programDomains", rows(row.program_domains)}});
    auto clauses = Json::array();
    for (const auto& row : query.spec_clauses) {
        auto links = Json::array();
        for (const auto& link : row.program_domains)
            links.push_back(
                {{"programDomainId", link.program_domain_id},
                 {"weight", link.weight},
                 {"evidence",
                  {{"codeSymbols", web_cache::encode(link.evidence.code_symbols)},
                   {"specClause", web_cache::encode(link.evidence.spec_clause)}}}});
        clauses.push_back({{"specClauseId", row.spec_clause_id},
                           {"programDomains", std::move(links)}});
    }
    return {{"programDomains", std::move(programs)},
            {"businessDomains", std::move(businesses)},
            {"specClauses", std::move(clauses)}};
}

Json encode(const BusinessDomainView& view) {
    return {{"domains", rows(view.domains)},
            {"relations", rows(view.relations)},
            {"unlinkedProgramDomains", rows(view.unlinked_program_domains)}};
}

Json encode(const ProgramDomainView& view) {
    return {{"layers", rows(view.layers)},
            {"diagnostics", rows(view.diagnostics)},
            {"classDiagram", view.class_diagram},
            {"dependencies", rows(view.dependencies)},
            {"modularity", view.modularity},
            {"proposals", rows(view.proposals)}};
}

Json encode(const entrypoints::EntryPointSummary& entry,
            const std::vector<std::string>& scene_ids) {
    Json row = {{"id", entry.id},
                {"classes", names_of(kEntryClasses, entry.classes)},
                {"detector", names_of(kDetectors, entry.detector)},
                {"symbol",
                 {{"anchor", entry.symbol.anchor.value},
                  {"name", entry.symbol.name},
                  {"path", entry.symbol.path},
                  {"line", entry.symbol.line}}}};
    if (entry.phase && !entry.phase->empty()) row["phase"] = *entry.phase;
    row["reached"] = entry.reached;
    row["maxDistance"] = entry.max_distance;
    row["activatesDomains"] = {{"business", entry.activates_domains.business},
                               {"program", entry.activates_domains.program}};
    row["frontierCount"] = entry.frontier_count;
    row["sceneIds"] = scene_ids;
    return row;
}

Json encode(const entrypoints::EntryPointNode& node) {
    auto distance = Json::object();
    for (const auto& [entry, steps] : node.distance) distance[entry] = steps;
    auto via = Json::object();
    for (const auto& [entry, anchor] : node.via) via[entry] = anchor;
    auto frontier = Json::array();
    for (const auto& call : node.frontier) {
        Json row = {{"calleeName", call.callee_name}};
        if (call.receiver_type) row["receiverType"] = *call.receiver_type;
        row["reason"] = web::detail::reason_name(call.reason);
        frontier.push_back(std::move(row));
    }
    Json row = {{"anchor", node.anchor},
                {"name", node.name},
                {"path", node.path},
                {"reachedFrom", node.reached_from},
                {"distance", std::move(distance)},
                {"via", std::move(via)},
                {"frontier", std::move(frontier)}};
    if (node.owner) row["owner"] = *node.owner;
    if (node.program_domain) row["programDomain"] = *node.program_domain;
    return row;
}

Json encode(const entrypoints::EntryPointEdge& edge) {
    return {{"from", edge.from},
            {"to", edge.to},
            {"kind", records::name(edge.kind)},
            {"onTreeOf", edge.on_tree_of}};
}

Json encode(const entrypoints::UnrootedSymbol& symbol) {
    return {{"anchor", symbol.anchor}, {"name", symbol.name}, {"path", symbol.path}};
}

Json encode(const entrypoints::EntryPointDiagnostic& diagnostic) {
    Json row = {{"kind", name(kDiagnostics, diagnostic.kind)}, {"message", diagnostic.message}};
    if (diagnostic.entry_id) row["entryId"] = *diagnostic.entry_id;
    return row;
}

} // namespace anatomia::web_cache
