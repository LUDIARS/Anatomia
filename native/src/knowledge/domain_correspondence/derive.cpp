#include "knowledge/domain_correspondence/derive.hpp"

#include "knowledge/derived.hpp"

#include <lapilli/text.hpp>

#include <algorithm>
#include <map>
#include <set>

namespace anatomia::knowledge {
namespace {
using Source = DomainCorrespondenceSource;
using Sources = std::vector<Source>;
using Keys = std::vector<std::string>;
using Index = std::map<std::string, Keys>;
using Clause = SpecClauseProgramDomainCorrespondence;
using Kind = KnowledgeNodeKind;
struct Links {
    Index codes;
    Index owners;
    Index clauses;
    std::map<std::string, Index> programs;
};
void add(Keys& keys, const std::string& id) {
    if (std::ranges::find(keys, id) == keys.end()) keys.push_back(id);
}
Source source(const KnowledgeNode& node) {
    Source ref{node.id, node.revision.source_path.value_or(""), {}};
    if (node.revision.source_range) ref.line = node.revision.source_range->start_line;
    return ref;
}
Sources sources(const Keys& keys, const KnowledgeGraph& graph) {
    std::set<std::string> seen;
    Sources rows;
    for (const auto& key : keys)
        if (const auto* node = graph.nodes.get(key); node && seen.insert(key).second)
            rows.push_back(source(*node));
    std::ranges::stable_sort(rows, detail::precedes_id, &Source::id);
    return rows;
}
Links index_links(const KnowledgeGraph& graph) {
    Links links;
    Keys programs;
    for (const auto& [id, edge] : graph.edges) {
        if (edge.kind == KnowledgeEdgeKind::ProgramDomainContainsCode) {
            add(links.codes[edge.from], edge.to);
            add(programs, edge.from);
        }
        if (edge.kind == KnowledgeEdgeKind::DomainOwnsCode) add(links.owners[edge.to], edge.from);
        if (edge.kind != KnowledgeEdgeKind::CodeRelatesSpec) continue;
        const auto* from = graph.nodes.get(edge.from);
        const auto* to = graph.nodes.get(edge.to);
        if (!from || !to || from->id.empty() || to->id.empty()) continue;
        if (to->kind == Kind::CodeSymbol) std::swap(from, to);
        if (from->kind == Kind::CodeSymbol && to->kind == Kind::SpecClause)
            add(links.clauses[from->id], to->id);
    }
    for (const auto& program : programs)
        for (const auto& code : links.codes[program])
            for (const auto& clause : links.clauses[code])
                add(links.programs[clause][program], code);
    return links;
}
ProgramDomainCorrespondence for_program(const std::string& program, const KnowledgeGraph& graph,
                                        Links& links) {
    ProgramDomainCorrespondence row{program, {}, {}, 0};
    Index by_owner;
    Keys owners, unlinked;
    auto& codes = links.codes[program];
    std::ranges::sort(codes, lapilli::text::JsLess{});
    for (const auto& code : codes) {
        if (links.owners[code].empty()) unlinked.push_back(code);
        for (const auto& owner : links.owners[code]) {
            add(owners, owner);
            by_owner[owner].push_back(code);
        }
    }
    std::ranges::stable_sort(owners, detail::precedes_id);
    for (const auto& owner : owners) {
        const auto& keys = by_owner[owner];
        Keys clauses;
        for (const auto& code : keys)
            for (const auto& clause : links.clauses[code]) clauses.push_back(clause);
        row.business_domains.push_back(
            {owner, keys.size(), {sources(keys, graph), sources(clauses, graph)}});
    }
    row.unlinked_code_symbols = sources(unlinked, graph);
    row.unlinked_code_symbol_count = unlinked.size();
    return row;
}
} // namespace
DomainCorrespondenceQuery derive_domain_correspondence(const KnowledgeGraph& graph) {
    auto links = index_links(graph);
    DomainCorrespondenceQuery query;
    Keys programs, business;
    for (const auto& [id, node] : graph.nodes) {
        if (node.kind == Kind::ProgramDomain) programs.push_back(id);
        if (node.kind == Kind::Domain) business.push_back(id);
        if (node.kind != Kind::SpecClause) continue;
        Clause row{id, {}};
        for (const auto& [program, codes] : links.programs[id])
            row.program_domains.push_back(
                {program, codes.size(), {sources(codes, graph), source(node)}});
        std::ranges::stable_sort(row.program_domains, detail::precedes_id,
                                 &Clause::Program::program_domain_id);
        query.spec_clauses.push_back(std::move(row));
    }
    std::ranges::stable_sort(query.spec_clauses, detail::precedes_id, &Clause::spec_clause_id);
    std::ranges::sort(programs, lapilli::text::JsLess{});
    std::ranges::sort(business, lapilli::text::JsLess{});
    for (const auto& program : programs)
        query.program_domains.push_back(for_program(program, graph, links));
    for (const auto& id : business) {
        BusinessDomainCorrespondence row{id, {}};
        for (const auto& program : query.program_domains)
            for (const auto& item : program.business_domains)
                if (item.business_domain_id == id)
                    row.program_domains.push_back(
                        {program.program_domain_id, item.weight, item.evidence});
        std::ranges::stable_sort(row.program_domains, detail::precedes_id,
                                 &BusinessToProgramCorrespondence::program_domain_id);
        query.business_domains.push_back(std::move(row));
    }
    return query;
}
} // namespace anatomia::knowledge
