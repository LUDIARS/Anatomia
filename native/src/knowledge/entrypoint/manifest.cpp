#include "knowledge/manifest.hpp"

#include "entrypoints/types.hpp"

namespace anatomia::knowledge::detail {
namespace {
using entrypoints::EntryClass;
using entrypoints::EntryDetectorName;
using entrypoints::EntryPointNode;
using entrypoints::EntryPointSummary;
constexpr auto kClasses =
    std::to_array<std::string_view>({"process", "http-route", "cli-command", "event-handler",
                                     "scheduled", "framework-lifecycle", "screen", "explicit"});
constexpr auto kDetectors = std::to_array<std::string_view>(
    {"explicit-config", "explicit-annotation", "process-main", "http-route", "cli-command",
     "event-handler", "scheduled", "framework-lifecycle", "screen"});
constexpr auto kDiagnostics =
    std::to_array<std::string_view>({"max-depth", "no-entry-detected", "config-invalid"});
constexpr auto kUnresolved = std::to_array<std::string_view>(
    {"abstract-no-impl", "external-type", "unresolved-receiver", "no-local-candidate"});
constexpr auto kEdges = std::to_array<std::string_view>(
    {"calls", "depends", "reads", "writes", "implements", "overrides", "includes"});

// Check metadata and array shapes before decoding the typed graph.
void check_envelope(const Json& value) {
    if (!value.is_object())
        throw std::invalid_argument("entry-point graph manifest must be an object");
    const auto message = "entry-point graph manifest has an invalid schema";
    if (!value.contains("schemaVersion") ||
        value.at("schemaVersion") != EntryPointGraphManifest::kSchemaVersion ||
        !value.contains("projectionSchema") ||
        value.at("projectionSchema") != EntryPointGraphManifest::kProjectionSchema)
        throw std::invalid_argument(message);
    for (auto name : {"projectId", "knowledgeHead", "sourceRevision", "definitionFingerprint"})
        if (!value.contains(name) || !value.at(name).is_string())
            throw std::invalid_argument(message);
    for (auto name : {"entries", "graphNodes", "graphEdges", "unrooted", "diagnostics"})
        if (!value.contains(name) || !value.at(name).is_array())
            throw std::invalid_argument(message);
}

EntryPointSummary decode_summary(const Json& value) {
    EntryPointSummary summary;
    value.at("id").get_to(summary.id);
    for (auto name : {"classes", "detector"})
        if (!value.at(name).is_array())
            throw std::invalid_argument("entry classification must be an array");
    for (const auto& item : value.at("classes"))
        summary.classes.push_back(manifest_enum<EntryClass>(item, kClasses));
    for (const auto& item : value.at("detector"))
        summary.detector.push_back(manifest_enum<EntryDetectorName>(item, kDetectors));
    const auto& symbol = value.at("symbol");
    symbol.at("anchor").get_to(summary.symbol.anchor.value);
    symbol.at("name").get_to(summary.symbol.name);
    symbol.at("path").get_to(summary.symbol.path);
    summary.symbol.line = manifest_index(symbol.at("line"));
    summary.phase = optional_text(value, "phase");
    summary.reached = manifest_index(value.at("reached"));
    summary.max_distance = manifest_index(value.at("maxDistance"));
    summary.frontier_count = manifest_index(value.at("frontierCount"));
    value.at("activatesDomains").at("business").get_to(summary.activates_domains.business);
    value.at("activatesDomains").at("program").get_to(summary.activates_domains.program);
    return summary;
}

EntryPointNode decode_node(const Json& value) {
    EntryPointNode node;
    value.at("anchor").get_to(node.anchor);
    value.at("name").get_to(node.name);
    value.at("path").get_to(node.path);
    value.at("reachedFrom").get_to(node.reached_from);
    if (!value.at("distance").is_object() || !value.at("via").is_object() ||
        !value.at("frontier").is_array())
        throw std::invalid_argument("entry-point graph node has an invalid schema");
    for (const auto& [key, line] : value.at("distance").items())
        node.distance.set(key, manifest_index(line));
    for (const auto& [key, via] : value.at("via").items())
        node.via.set(key, via.get_ref<const std::string&>());
    node.owner = optional_text(value, "owner");
    node.program_domain = optional_text(value, "programDomain");
    for (const auto& item : value.at("frontier")) {
        node.frontier.push_back({item.at("calleeName").get_ref<const std::string&>(),
                                 optional_text(item, "receiverType"),
                                 manifest_enum<UnresolvedReason>(item.at("reason"), kUnresolved)});
    }
    return node;
}

} // namespace
Json entry_summary_json(const entrypoints::EntryPointSummary& summary) {
    Json classes = Json::array();
    for (auto value : summary.classes)
        classes.push_back(kClasses.at(static_cast<std::size_t>(value)));
    Json detectors = Json::array();
    for (auto value : summary.detector)
        detectors.push_back(kDetectors.at(static_cast<std::size_t>(value)));
    const auto& symbol = summary.symbol;
    Json record = {{"id", summary.id},
                   {"classes", classes},
                   {"detector", detectors},
                   {"symbol",
                    {{"anchor", symbol.anchor.value},
                     {"name", symbol.name},
                     {"path", symbol.path},
                     {"line", symbol.line}}},
                   {"reached", summary.reached},
                   {"maxDistance", summary.max_distance},
                   {"frontierCount", summary.frontier_count},
                   {"activatesDomains",
                    {{"business", summary.activates_domains.business},
                     {"program", summary.activates_domains.program}}}};
    if (summary.phase) record["phase"] = *summary.phase;
    return record;
}

namespace {
Json graph_node_json(const EntryPointNode& node) {
    Json record = {{"anchor", node.anchor},      {"name", node.name},
                   {"path", node.path},          {"reachedFrom", node.reached_from},
                   {"distance", Json::object()}, {"via", Json::object()},
                   {"frontier", Json::array()}};
    if (node.owner) record["owner"] = *node.owner;
    if (node.program_domain) record["programDomain"] = *node.program_domain;
    for (const auto& [key, line] : node.distance) record["distance"][key] = line;
    for (const auto& [key, via] : node.via) record["via"][key] = via;
    for (const auto& item : node.frontier) {
        Json edge = {{"calleeName", item.callee_name},
                     {"reason", kUnresolved.at(static_cast<std::size_t>(item.reason))}};
        if (item.receiver_type) edge["receiverType"] = *item.receiver_type;
        record["frontier"].push_back(std::move(edge));
    }
    return record;
}
} // namespace

EntryPointGraphManifest decode_entry_manifest(const Json& value) {
    check_envelope(value);
    EntryPointGraphManifest manifest;
    value.at("projectId").get_to(manifest.project_id);
    value.at("knowledgeHead").get_to(manifest.knowledge_head);
    value.at("sourceRevision").get_to(manifest.source_revision);
    value.at("definitionFingerprint").get_to(manifest.definition_fingerprint);
    auto graph = std::make_shared<entrypoints::EntryPointGraph>();
    graph->project_id = manifest.project_id;
    graph->source_revision = manifest.source_revision;
    graph->definition_fingerprint = manifest.definition_fingerprint;
    for (const auto& entry : value.at("entries")) graph->entries.push_back(decode_summary(entry));
    for (const auto& node : value.at("graphNodes")) graph->nodes.push_back(decode_node(node));
    for (const auto& edge : value.at("graphEdges")) {
        entrypoints::EntryPointEdge decoded;
        edge.at("from").get_to(decoded.from);
        edge.at("to").get_to(decoded.to);
        decoded.kind = manifest_enum<EdgeKind>(edge.at("kind"), kEdges);
        edge.at("onTreeOf").get_to(decoded.on_tree_of);
        graph->edges.push_back(std::move(decoded));
    }
    for (const auto& item : value.at("unrooted")) {
        graph->unrooted.push_back({item.at("anchor").get_ref<const std::string&>(),
                                   item.at("name").get_ref<const std::string&>(),
                                   item.at("path").get_ref<const std::string&>()});
    }
    for (const auto& item : value.at("diagnostics")) {
        graph->diagnostics.push_back(
            {manifest_enum<entrypoints::EntryPointDiagnosticKind>(item.at("kind"), kDiagnostics),
             item.at("message").get_ref<const std::string&>(), optional_text(item, "entryId")});
    }
    manifest.graph = std::move(graph);
    return manifest;
}

// Keep log records separate from graphNodes and graphEdges on disk.
Json entry_manifest_json(const EntryPointGraphManifest& manifest) {
    if (!manifest.graph) throw std::invalid_argument("entry-point graph is missing");
    Json value = {{"schemaVersion", EntryPointGraphManifest::kSchemaVersion},
                  {"projectionSchema", EntryPointGraphManifest::kProjectionSchema},
                  {"projectId", manifest.project_id},
                  {"knowledgeHead", manifest.knowledge_head},
                  {"sourceRevision", manifest.source_revision},
                  {"definitionFingerprint", manifest.definition_fingerprint}};
    for (auto name : {"entries", "graphNodes", "graphEdges", "unrooted", "diagnostics"})
        value[name] = Json::array();
    const auto& graph = *manifest.graph;
    for (const auto& entry : graph.entries) value["entries"].push_back(entry_summary_json(entry));
    for (const auto& node : graph.nodes) value["graphNodes"].push_back(graph_node_json(node));
    for (const auto& edge : graph.edges) {
        value["graphEdges"].push_back({{"from", edge.from},
                                       {"to", edge.to},
                                       {"kind", kEdges.at(static_cast<std::size_t>(edge.kind))},
                                       {"onTreeOf", edge.on_tree_of}});
    }
    for (const auto& item : graph.unrooted) {
        value["unrooted"].push_back(
            {{"anchor", item.anchor}, {"name", item.name}, {"path", item.path}});
    }
    for (const auto& item : graph.diagnostics) {
        Json diagnostic = {{"kind", kDiagnostics.at(static_cast<std::size_t>(item.kind))},
                           {"message", item.message}};
        if (item.entry_id) diagnostic["entryId"] = *item.entry_id;
        value["diagnostics"].push_back(std::move(diagnostic));
    }
    return value;
}
} // namespace anatomia::knowledge::detail
