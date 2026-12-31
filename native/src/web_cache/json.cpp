#include "web_cache/json.hpp"

#include <utility>

namespace anatomia::web_cache {
namespace {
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

Json encode(const BusinessDomain::SpecRef& ref);
Json encode(const BusinessDomain::Program& program);
Json encode(const BusinessDomainRelation& relation);
Json encode(const BusinessDomain& domain);
Json encode(const BusinessDomainView::Unlinked& unlinked);
Json encode(const ModuleDependency& dependency);
Json encode(const ProgramDomainDetail::Module& module);
Json encode(const ProgramDomainDetail& domain);
Json encode(const ProgramDomainView::Layer& layer);
Json encode(const ProgramDomainView::Diagnostic& diagnostic);
Json encode(const ProgramDomainView::Dependency& dependency);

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
            links.push_back({{"programDomainId", link.program_domain_id},
                             {"weight", link.weight},
                             {"evidence",
                              {{"codeSymbols", web_cache::encode(link.evidence.code_symbols)},
                               {"specClause", web_cache::encode(link.evidence.spec_clause)}}}});
        clauses.push_back(
            {{"specClauseId", row.spec_clause_id}, {"programDomains", std::move(links)}});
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
    auto proposals = Json::array();
    for (const auto& proposal : view.proposals) proposals.push_back(review::to_json(proposal));
    return {{"layers", rows(view.layers)},        {"diagnostics", rows(view.diagnostics)},
            {"classDiagram", view.class_diagram}, {"dependencies", rows(view.dependencies)},
            {"modularity", view.modularity},      {"proposals", std::move(proposals)}};
}

} // namespace anatomia::web_cache
