#include "entrypoints/json.hpp"

#include "entrypoints/names.hpp"

namespace anatomia::entrypoints {
namespace {
Json classes_json(const std::vector<EntryClass>& classes) {
    auto out = Json::array();
    for (const auto kind : classes) out.push_back(detail::class_name(kind));
    return out;
}
Json detectors_json(const std::vector<EntryDetectorName>& detectors) {
    auto out = Json::array();
    for (const auto name : detectors)
        out.push_back(detail::kDetectors.at(static_cast<std::size_t>(name)));
    return out;
}
std::string_view edge_name(EdgeKind kind) {
    return detail::kEdges.at(static_cast<std::size_t>(kind));
}
Json symbol_json(const EntryPointSymbol& symbol) {
    return {{"anchor", symbol.anchor.value},
            {"name", symbol.name},
            {"path", symbol.path},
            {"line", symbol.line}};
}
Json diagnostics_json(const std::vector<EntryPointDiagnostic>& diagnostics) {
    auto out = Json::array();
    for (const auto& item : diagnostics) {
        Json row = {{"kind", detail::kDiagnostics.at(static_cast<std::size_t>(item.kind))},
                    {"message", item.message}};
        if (item.entry_id) row["entryId"] = *item.entry_id;
        out.push_back(std::move(row));
    }
    return out;
}

Json summary_json(const EntryPointSummary& entry) {
    Json out = {{"id", entry.id},
                {"classes", classes_json(entry.classes)},
                {"detector", detectors_json(entry.detector)},
                {"symbol", symbol_json(entry.symbol)}};
    if (entry.phase) out["phase"] = *entry.phase;
    out["reached"] = entry.reached;
    out["maxDistance"] = entry.max_distance;
    out["activatesDomains"] = {{"business", entry.activates_domains.business},
                               {"program", entry.activates_domains.program}};
    out["frontierCount"] = entry.frontier_count;
    return out;
}

Json node_json(const EntryPointNode& node) {
    auto distance = Json::object();
    for (const auto& [entry, steps] : node.distance) distance[entry] = steps;
    auto via = Json::object();
    for (const auto& [entry, parent] : node.via) via[entry] = parent;
    auto frontier = Json::array();
    for (const auto& drop : node.frontier) {
        Json row = {{"calleeName", drop.callee_name}};
        if (drop.receiver_type) row["receiverType"] = *drop.receiver_type;
        row["reason"] = detail::reason_name(drop.reason);
        frontier.push_back(std::move(row));
    }
    Json out = {{"anchor", node.anchor},
                {"name", node.name},
                {"path", node.path},
                {"reachedFrom", node.reached_from},
                {"distance", std::move(distance)},
                {"via", std::move(via)},
                {"frontier", std::move(frontier)}};
    if (node.owner) out["owner"] = *node.owner;
    if (node.program_domain) out["programDomain"] = *node.program_domain;
    return out;
}

Json rules_json(const std::vector<EntryPointRule>& rules) {
    auto out = Json::array();
    for (const auto& rule : rules) {
        auto row = Json::object();
        if (rule.symbol) row["symbol"] = *rule.symbol;
        if (rule.path_glob) row["pathGlob"] = *rule.path_glob;
        if (rule.name_pattern) row["namePattern"] = *rule.name_pattern;
        if (rule.entry_class) row["class"] = detail::class_name(*rule.entry_class);
        out.push_back(std::move(row));
    }
    return out;
}
} // namespace

Json graph_json(const EntryPointGraph& graph) {
    auto entries = Json::array();
    for (const auto& entry : graph.entries) entries.push_back(summary_json(entry));
    auto nodes = Json::array();
    for (const auto& node : graph.nodes) nodes.push_back(node_json(node));
    auto edges = Json::array();
    for (const auto& edge : graph.edges)
        edges.push_back({{"from", edge.from},
                         {"to", edge.to},
                         {"kind", edge_name(edge.kind)},
                         {"onTreeOf", edge.on_tree_of}});
    auto unrooted = Json::array();
    for (const auto& symbol : graph.unrooted)
        unrooted.push_back(
            {{"anchor", symbol.anchor}, {"name", symbol.name}, {"path", symbol.path}});
    return {{"schemaVersion", EntryPointGraph::kSchemaVersion},
            {"projectId", graph.project_id},
            {"sourceRevision", graph.source_revision},
            {"definitionFingerprint", graph.definition_fingerprint},
            {"entries", std::move(entries)},
            {"nodes", std::move(nodes)},
            {"edges", std::move(edges)},
            {"unrooted", std::move(unrooted)},
            {"diagnostics", diagnostics_json(graph.diagnostics)}};
}

Json manifest_json(const EntryPointManifest& manifest) {
    auto entries = Json::array();
    for (const auto& entry : manifest.entries) {
        Json row = {{"id", entry.id},
                    {"classes", classes_json(entry.classes)},
                    {"detector", detectors_json(entry.detector)},
                    {"symbol", symbol_json(entry.symbol)}};
        if (entry.phase) row["phase"] = *entry.phase;
        row["reasons"] = entry.reasons;
        entries.push_back(std::move(row));
    }
    const auto& config = manifest.config;
    auto edges = Json::array();
    for (const auto kind : config.traversal.edge_kinds) edges.push_back(edge_name(kind));
    return {{"entries", std::move(entries)},
            {"diagnostics", diagnostics_json(manifest.diagnostics)},
            {"config",
             {{"includeTests", config.include_tests},
              {"include", rules_json(config.include)},
              {"exclude", rules_json(config.exclude)},
              {"traversal",
               {{"edgeKinds", std::move(edges)}, {"maxDepth", config.traversal.max_depth}}}}}};
}

} // namespace anatomia::entrypoints
