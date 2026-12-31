#include "knowledge/domain/ux_critical.hpp"

#include "knowledge/derived.hpp"

#include <lapilli/text.hpp>

#include <algorithm>
#include <map>
#include <set>

namespace anatomia::knowledge {
namespace {
using Ids = std::set<std::string, lapilli::text::JsLess>;
std::optional<std::string> anchor(const KnowledgeNode* node) {
    if (!node || !node->revision.content_fingerprint.starts_with("anchor:")) return {};
    return node->revision.content_fingerprint.substr(7);
}
std::string normalize_slashes(std::string input) {
    std::ranges::replace(input, '\\', '/');
    return input;
}
} // namespace
std::vector<UxCriticalFinding> derive_ux_critical_domains(const KnowledgeGraph& state,
                                                          const UxCriticalSurface& surface,
                                                          const SourcePathLookup& lookup) {
    const Ids entries(surface.entry_code_symbol_ids.begin(), surface.entry_code_symbol_ids.end());
    Ids files;
    for (const auto& path : surface.screen_files)
        if (!path.empty()) files.insert(normalize_slashes(path));
    std::map<std::string, Ids> by_domain;
    for (const auto& [id, edge] : state.edges) {
        if (edge.kind != KnowledgeEdgeKind::DomainOwnsCode) continue;
        const auto* symbol = state.nodes.get(edge.to);
        std::optional<std::string> path;
        if (lookup)
            path = lookup(edge.to);
        else if (symbol && symbol->revision.source_path)
            path = normalize_slashes(*symbol->revision.source_path);
        const auto key = anchor(symbol);
        if (entries.contains(edge.to) || (key && entries.contains(*key)) ||
            (path && files.contains(*path)))
            by_domain[edge.from].insert(edge.to);
    }
    std::vector<UxCriticalFinding> result;
    for (const auto& [id, node] : state.nodes) {
        if (node.kind != KnowledgeNodeKind::Domain) continue;
        std::optional<bool> declared;
        if (node.data && node.data->contains("uxCritical") &&
            node.data->at("uxCritical").is_boolean())
            declared = node.data->at("uxCritical").get<bool>();
        const auto& evidence = by_domain[id];
        const bool derived = !evidence.empty();
        result.push_back({id,
                          declared.value_or(derived),
                          declared,
                          derived,
                          {evidence.begin(), evidence.end()},
                          declared && *declared != derived});
    }
    std::ranges::stable_sort(result, detail::precedes_id, &UxCriticalFinding::domain_id);
    return result;
}
lapilli::OrderedSet<std::string> ux_critical_domain_ids(
    std::span<const UxCriticalFinding> findings) {
    lapilli::OrderedSet<std::string> result;
    for (const auto& finding : findings)
        if (finding.ux_critical) result.add(finding.domain_id);
    return result;
}
std::vector<std::string> resolve_ux_critical_detection_domains(
    const KnowledgeGraph& state, const lapilli::OrderedSet<std::string>& critical,
    std::span<const DetectionDomainImplementors> implementors) {
    Ids symbols;
    for (const auto& [id, edge] : state.edges) {
        if (edge.kind != KnowledgeEdgeKind::DomainOwnsCode || !critical.has(edge.from)) continue;
        symbols.insert(edge.to);
        if (const auto key = anchor(state.nodes.get(edge.to))) symbols.insert(*key);
    }
    Ids result;
    for (const auto& item : implementors)
        if (std::ranges::any_of(item.implementors,
                                [&](const auto& key) { return symbols.contains(key); }))
            result.insert(item.domain);
    return {result.begin(), result.end()};
}
} // namespace anatomia::knowledge
