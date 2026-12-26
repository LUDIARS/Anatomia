#include "knowledge/entrypoint/derive.hpp"

#include "entrypoints/types.hpp"
#include "knowledge/base/identity.hpp"
#include "knowledge/derived.hpp"
#include "knowledge/manifest.hpp"
#include "knowledge/persistence.hpp"

#include <algorithm>
#include <map>

namespace anatomia::knowledge {
namespace {
using Summary = entrypoints::EntryPointSummary;
using Functions = std::map<std::string, const FunctionNode*>;
using Kind = KnowledgeEdgeKind;

KnowledgeNode entry_node(const Summary& entry, const std::string& id, const std::string& owner,
                         const std::string& revision, const Json& summary) {
    const auto& symbol = entry.symbol;
    Json data = {{"derivedOwner", owner},
                 {"anchorId", symbol.anchor.value},
                 {"name", symbol.name},
                 {"path", symbol.path},
                 {"classes", summary.at("classes")},
                 {"detector", summary.at("detector")},
                 {"reached", entry.reached},
                 {"maxDistance", entry.max_distance},
                 {"frontierCount", entry.frontier_count}};
    if (entry.phase && !entry.phase->empty()) data["phase"] = *entry.phase;
    return {id,
            KnowledgeNodeKind::EntryPoint,
            std::nullopt,
            {revision, "anchor:" + symbol.anchor.value, symbol.path,
             SourceLines{symbol.line, symbol.line}},
            std::move(data)};
}

// Emit one entry node and only the symbol and domain links backed by known IDs.
KnowledgeStatus add_entry(CanonicalEntryPointGraph& result, const Summary& entry,
                          const Functions& functions, const MaterializeEntryPointInput& input) {
    const auto owner = "entry-point:" + result.project_id;
    const auto& anchor = entry.symbol.anchor.value;
    const auto id = entry_point_entity_id(result.project_id, anchor);
    if (!id)
        return detail::knowledge_failure(KnowledgeError::InvalidInput,
                                         std::string{to_string(id.error())});
    const auto summary = detail::entry_summary_json(entry);
    result.nodes.push_back(entry_node(entry, *id, owner, result.source_revision, summary));
    const auto found = functions.find(anchor);
    if (found != functions.end()) {
        const auto& fn = *found->second;
        CodeSymbolSource source{fn.id, fn.name, fn.signature, fn.signature_shape, fn.source_range};
        auto symbol = describe_code_symbol(result.project_id, input.project_root, source,
                                           result.source_revision);
        if (!symbol) return Unexpected{symbol.error()};
        result.nodes.push_back(detail::derived_symbol(owner, *symbol));
        result.edges.push_back(detail::derived_edge(owner, Kind::EntryPointHasSymbol, *id,
                                                    symbol->symbol_id,
                                                    {{"classes", summary.at("classes")}}));
    }
    for (const auto& domain : entry.activates_domains.business) {
        if (!input.known_domain_ids || !input.known_domain_ids->has(domain)) continue;
        result.edges.push_back(
            detail::derived_edge(owner, Kind::EntryPointActivatesDomain, *id, domain));
    }
    return std::monostate{};
}
} // namespace

// Keep the last function for each anchor and sort all records by their stable IDs.
KnowledgeResult<CanonicalEntryPointGraph> materialize_entry_point_graph(
    const MaterializeEntryPointInput& input) {
    if (!input.graph)
        return detail::knowledge_failure(KnowledgeError::InvalidInput,
                                         "entry-point graph is missing");
    try {
        const auto& graph = *input.graph;
        CanonicalEntryPointGraph result{graph.project_id,
                                        graph.source_revision,
                                        graph.definition_fingerprint,
                                        input.graph,
                                        {},
                                        {}};
        Functions functions;
        for (const auto& fn : input.functions)
            if (fn.id && !fn.id->value.empty()) functions[fn.id->value] = &fn;
        for (const auto& entry : graph.entries) {
            const auto status = add_entry(result, entry, functions, input);
            if (!status) return Unexpected{status.error()};
        }
        const auto less = [](const auto& lhs, const auto& rhs) {
            return detail::precedes_id(lhs.id, rhs.id);
        };
        std::stable_sort(result.nodes.begin(), result.nodes.end(), less);
        std::stable_sort(result.edges.begin(), result.edges.end(), less);
        return result;
    } catch (const std::exception& ex) {
        return detail::knowledge_failure(KnowledgeError::Analysis, ex.what());
    }
}
} // namespace anatomia::knowledge
