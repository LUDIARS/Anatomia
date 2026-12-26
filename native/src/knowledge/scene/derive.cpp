#include "knowledge/scene/derive.hpp"

#include "core/analyze.hpp"
#include "graph/traverse.hpp"
#include "knowledge/base/identity.hpp"
#include "knowledge/manifest.hpp"
#include "knowledge/persistence.hpp"
#include "relationships.hpp"

#include <lapilli/text.hpp>

#include <algorithm>
#include <set>

namespace anatomia::knowledge {
namespace {
using Seed = SceneDefinitionSeed;
using Symbol = AnalyzedCodeSymbolEvidence;
using Kind = KnowledgeEdgeKind;
using SortedIds = std::set<std::string, lapilli::text::JsLess>;
using Reached = std::vector<detail::ReachedSymbol>;
using Parents = std::map<std::string, std::set<std::string>>;
using detail::derived_edge;
using detail::scene_fingerprint;
using detail::SceneOutput;

Symbol describe_node(const SceneDerivationView& input, const CodeNode& node) {
    CodeSymbolSource source{node.id, node.name, std::nullopt, node.signature_shape,
                            node.source_range};
    auto evidence = describe_code_symbol(input.project_id, input.context.repo_path, source,
                                         input.source_revision);
    if (!evidence) throw std::invalid_argument(evidence.error().message);
    return std::move(*evidence);
}

void include_code_node(SceneOutput& output, const KnowledgeGraph& state, const Symbol& symbol) {
    const auto* existing = state.nodes.get(symbol.symbol_id);
    if (existing && (!existing->data || !existing->data->contains("derivedOwner") ||
                     existing->data->at("derivedOwner") != output.owner))
        return;
    Json data = {{"language", symbol.language},
                 {"qualifiedName", symbol.qualified_name},
                 {"signature", symbol.signature},
                 {"signatureShape", symbol.signature_shape},
                 {"derivedOwner", output.owner}};
    RevisionEvidence revision{symbol.source_revision, symbol.content_fingerprint,
                              symbol.source_path, SourceLines{symbol.start_line, symbol.end_line}};
    output.graph.nodes.push_back({symbol.symbol_id,
                                  KnowledgeNodeKind::CodeSymbol,
                                  {},
                                  std::move(revision),
                                  std::move(data)});
}

// Keep direct symbols on a tombstone while leaving its active reachability empty.
Reached collect_reached(const SceneDerivationView& input, const Seed& seed, CanonicalScene& scene) {
    std::vector<AnchorId> anchors;
    SortedIds entries;
    const auto& graph = input.context.graph;
    for (const auto& anchor : seed.entry_anchor_ids) {
        const auto* node = graph.get_node(AnchorId{anchor});
        if (!node || node->id.value.empty()) continue;
        anchors.push_back(node->id);
        entries.insert(describe_node(input, *node).symbol_id);
    }
    scene.entry_code_symbol_ids.assign(entries.begin(), entries.end());
    Reached reached;
    if (seed.tombstone) return reached;
    SortedIds ids;
    for (const auto& anchor : graph::reach_closure(graph, anchors)) {
        const auto* node = graph.get_node(anchor);
        if (!node) throw std::invalid_argument("missing reached code node: " + anchor.value);
        reached.push_back({node, describe_node(input, *node)});
        ids.insert(reached.back().symbol.symbol_id);
    }
    std::stable_sort(reached.begin(), reached.end(), [](const auto& a, const auto& b) {
        return detail::precedes_id(a.symbol.symbol_id, b.symbol.symbol_id);
    });
    scene.reached_code_symbol_ids.assign(ids.begin(), ids.end());
    return reached;
}

CanonicalSceneElement resolve_element(SceneOutput& output, const SceneDerivationView& input,
                                      const Seed& parent, const std::string& id) {
    const auto& candidates = output.relations.definitions.at(id);
    const auto exact = std::ranges::find_if(
        candidates, [&](const auto* candidate) { return candidate->scene_id == id; });
    if (exact == candidates.end()) throw std::invalid_argument("unknown child scene: " + id);
    const auto* child = *exact;
    auto element_id = scene_element_entity_id(input.project_id, parent.scene_id, id);
    if (!element_id) throw std::invalid_argument(std::string{to_string(element_id.error())});
    CanonicalSceneElement element{std::move(*element_id), child->label, child->source_anchor, {}};
    for (const auto& anchor : child->entry_anchor_ids) {
        const auto* node = input.context.graph.get_node(AnchorId{anchor});
        if (!node || node->id.value.empty()) continue;
        auto symbol = describe_node(input, *node);
        include_code_node(output, input.knowledge_state, symbol);
        element.realized_by_code_symbol_ids.push_back(std::move(symbol.symbol_id));
    }
    std::ranges::sort(element.realized_by_code_symbol_ids, lapilli::text::JsLess{});
    return element;
}

void append_scene_nodes(SceneOutput& output, const CanonicalScene& scene) {
    auto data = detail::scene_json(scene);
    RevisionEvidence rev{
        scene.source_revision, scene_fingerprint(data), scene.source_anchor.path, {}};
    data["derivedOwner"] = output.owner;
    output.graph.nodes.push_back(
        {scene.id, KnowledgeNodeKind::Scene, scene.aliases, std::move(rev), data});
    for (std::size_t i = 0; i < scene.elements.size(); ++i) {
        const auto& element = scene.elements.at(i);
        const auto& record = data.at("elements").at(i);
        RevisionEvidence source{output.graph.source_revision,
                                scene_fingerprint(record),
                                element.source_anchor.path,
                                {}};
        Json evidence = {{"label", element.label},
                         {"sourceAnchor", record.at("sourceAnchor")},
                         {"derivedOwner", output.owner}};
        output.graph.nodes.push_back({element.id,
                                      KnowledgeNodeKind::SceneElement,
                                      {},
                                      std::move(source),
                                      std::move(evidence)});
        output.graph.edges.push_back(
            derived_edge(output.owner, Kind::SceneContains, scene.id, element.id));
        for (const auto& symbol : element.realized_by_code_symbol_ids) {
            output.graph.edges.push_back(
                derived_edge(output.owner, Kind::SceneElementRealizedBy, element.id, symbol));
        }
    }
}

// Distinguish direct entries from calls reached through the graph in each edge.
void append_activity(SceneOutput& output, const KnowledgeGraph& state, const CanonicalScene& scene,
                     const Reached& reached) {
    auto& edges = output.graph.edges;
    const auto& owner = output.owner;
    for (const auto& item : reached) {
        const auto& symbol = item.symbol;
        include_code_node(output, state, symbol);
        const bool entry = std::ranges::binary_search(scene.entry_code_symbol_ids, symbol.symbol_id,
                                                      lapilli::text::JsLess{});
        Json evidence = {
            {"reachability", entry ? "direct" : "reached"},
            {"sourceAnchor", symbol.source_path + ":" + std::to_string(symbol.start_line)}};
        edges.push_back(derived_edge(owner, Kind::SceneActivatesCode, scene.id, symbol.symbol_id,
                                     std::move(evidence)));
        if (entry)
            edges.push_back(derived_edge(owner, Kind::SceneHasEntry, scene.id, symbol.symbol_id));
    }
    for (const auto& id : scene.active_domain_ids)
        edges.push_back(derived_edge(owner, Kind::SceneActivatesDomain, scene.id, id,
                                     {{"derivedFrom", "domain-owns-code"}}));
    for (const auto& id : scene.related_spec_clause_ids)
        edges.push_back(derived_edge(owner, Kind::SceneRelatesSpec, scene.id, id,
                                     {{"derivedFrom", "reached-code-spec-link"}}));
    for (const auto& id : scene.transition_scene_ids)
        edges.push_back(derived_edge(owner, Kind::SceneTransitionsTo, scene.id, id));
}

void append_scene(SceneOutput& output, const SceneDerivationView& input, const Seed& seed,
                  Parents& parents) {
    CanonicalScene scene;
    scene.id = seed.scene_id;
    scene.native_identity = seed.native_identity;
    scene.reference_keys = seed.reference_keys;
    std::ranges::sort(scene.reference_keys, lapilli::text::JsLess{});
    scene.label = seed.label;
    scene.kind = seed.kind;
    scene.origin = seed.origin;
    scene.source_revision = seed.source_revision;
    scene.identity_basis = seed.identity_basis;
    scene.source_anchor = seed.source_anchor;
    scene.aliases = seed.aliases;
    std::ranges::sort(scene.aliases, lapilli::text::JsLess{});
    scene.tombstone = seed.tombstone;
    const auto reached = collect_reached(input, seed, scene);
    scene.contained_scene_ids =
        detail::scene_references(output.relations, seed, seed.contains_refs);
    scene.transition_scene_ids =
        detail::scene_references(output.relations, seed, seed.transition_refs);
    for (const auto& id : scene.contained_scene_ids) {
        scene.elements.push_back(resolve_element(output, input, seed, id));
        parents[id].insert(scene.id);
    }
    detail::collect_scene_links(output, input, scene, reached);
    append_scene_nodes(output, scene);
    append_activity(output, input.knowledge_state, scene, reached);
    output.graph.scenes.push_back(std::move(scene));
}

// Match JavaScript Map replacement order, then sort IDs with the shared en-US collator.
template <class T>
void sort_unique_records(std::vector<T>& records) {
    std::map<std::string, std::size_t> positions;
    std::vector<T> unique;
    for (auto& record : records) {
        const auto [it, fresh] = positions.try_emplace(record.id, unique.size());
        if (fresh)
            unique.push_back(std::move(record));
        else
            unique.at(it->second) = std::move(record);
    }
    std::stable_sort(unique.begin(), unique.end(),
                     [](const auto& a, const auto& b) { return detail::precedes_id(a.id, b.id); });
    records = std::move(unique);
}
} // namespace

KnowledgeResult<CanonicalSceneGraph> derive_canonical_scene_graph(
    const SceneDerivationView& input) {
    try {
        SceneOutput output{"scene-definition:" + std::string{input.project_id},
                           {},
                           detail::index_scene_relations(input)};
        output.graph.project_id = input.project_id;
        output.graph.source_revision = input.source_revision;
        Json definitions = Json::array();
        std::vector<const Seed*> ordered;
        for (const auto& seed : input.definitions) {
            definitions.push_back(detail::definition_json(seed));
            ordered.push_back(&seed);
        }
        output.graph.definition_fingerprint = scene_fingerprint(definitions);
        std::stable_sort(ordered.begin(), ordered.end(), [](const auto* a, const auto* b) {
            return detail::precedes_id(a->scene_id, b->scene_id);
        });
        Parents parents;
        for (const auto* seed : ordered) append_scene(output, input, *seed, parents);
        for (const auto& [child, owners] : parents) {
            if (owners.size() == 1)
                output.graph.edges.push_back(
                    derived_edge(output.owner, Kind::SubsceneOf, child, *owners.begin()));
        }
        sort_unique_records(output.graph.nodes);
        sort_unique_records(output.graph.edges);
        return std::move(output.graph);
    } catch (const std::exception& ex) {
        return detail::knowledge_failure(KnowledgeError::Analysis, ex.what());
    }
}
} // namespace anatomia::knowledge
