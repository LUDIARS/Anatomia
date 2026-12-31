// @spec 仕様リンク
#include "domains/core/spec_links.hpp"

#include "common/json_records.hpp"
#include "core/analyze.hpp"

#include <map>
#include <string_view>

namespace anatomia::domains {

Expected<std::vector<SpecLinkRow>, DomainDiagnostic> build_spec_links(
    const core::AnalysisContext& context) {
    std::vector<SpecLinkRow> rows;
    if (!context.links) return rows;
    // The last clause of a repeated id wins.
    std::map<std::string_view, const SpecClause*> clauses;
    if (context.spec_clauses)
        for (const auto& clause : *context.spec_clauses)
            clauses.insert_or_assign(clause.id, &clause);
    std::map<std::string_view, std::string_view> names;
    for (const auto& [key, node] : context.graph.raw().nodes)
        names.insert_or_assign(node.id.value, node.name);
    rows.reserve(context.links->size());
    for (const auto& link : *context.links) {
        const auto name = names.find(link.from.value);
        const auto clause = clauses.find(link.to);
        const auto known = clause != clauses.end();
        rows.push_back(
            {.from = link.from.value,
             .from_name = name == names.end() ? link.from.value : std::string{name->second},
             .to = link.to,
             .clause_heading = known ? clause->second->heading : link.to,
             .clause_file = known ? clause->second->source_file : std::string{},
             .confidence = link.confidence,
             .evidence = link.evidence,
             .ratified = link.ratified.value_or(false)});
    }
    return rows;
}

Json to_json(const SpecLinkRow& row) {
    return {{"from", row.from},
            {"fromName", row.from_name},
            {"to", row.to},
            {"clauseHeading", row.clause_heading},
            {"clauseFile", row.clause_file},
            {"confidence", row.confidence},
            {"evidence", records::name(row.evidence)},
            {"ratified", row.ratified}};
}

} // namespace anatomia::domains
