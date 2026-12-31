#include "relationships.hpp"

#include "common/js/node_path.hpp"
#include "core/analyze.hpp"
#include "knowledge/canonical_json.hpp"
#include "knowledge/manifest.hpp"
#include "knowledge/persistence.hpp"

#include <lapilli/text.hpp>

#include <algorithm>
#include <set>

namespace anatomia::knowledge::detail {
namespace {
using Seed = SceneDefinitionSeed;
using SortedIds = std::set<std::string, lapilli::text::JsLess>;
using Kind = KnowledgeEdgeKind;

std::string normalized(std::string path) {
    std::ranges::replace(path, '\\', '/');
    return path;
}

std::size_t directory_depth(const std::string& first, const std::string& second) {
    const auto a = normalized(first);
    const auto b = normalized(second);
    std::size_t depth = 0;
    for (std::size_t i = 0; i < std::min(a.size(), b.size()) && a.at(i) == b.at(i); ++i) {
        if (a.at(i) == '/') ++depth;
    }
    return depth;
}

// An exact ID wins, otherwise only a unique nearest active definition is usable.
const Seed* select_definition(const Seed& source, const std::string& reference,
                              const std::vector<const Seed*>& candidates) {
    const Seed* nearest = nullptr;
    std::size_t depth = 0;
    bool tied = false;
    std::vector<std::string> paths;
    for (const auto* item : candidates) {
        if (item->scene_id == reference) return item;
        if (item->tombstone) continue;
        paths.push_back(item->source_anchor.path);
        const auto score = directory_depth(source.source_anchor.path, item->source_anchor.path);
        if (!nearest || score > depth) {
            nearest = item;
            depth = score;
            tied = false;
        } else if (score == depth)
            tied = true;
    }
    if (!tied) return nearest;
    std::ranges::sort(paths, lapilli::text::JsLess{});
    throw std::invalid_argument("ambiguous scene reference \"" + reference +
                                "\" matches: " + lapilli::text::js_join(paths, ", "));
}

// Include every present source field in the fallback clause fingerprint.
Json clause_record(const SpecClause& clause) {
    constexpr auto kUnits = std::to_array<std::string_view>(
        {"heading", "paragraph", "list-item", "table-row", "definition", "code-reference"});
    Json record = {{"id", clause.id},
                   {"sourceFile", clause.source_file},
                   {"heading", clause.heading},
                   {"text", clause.text},
                   {"embedding", nullptr}};
    if (clause.document_id) record["documentId"] = *clause.document_id;
    if (clause.explicit_id) record["explicitId"] = *clause.explicit_id;
    if (clause.unit_kind)
        record["unitKind"] = kUnits.at(static_cast<std::size_t>(*clause.unit_kind));
    if (clause.structural_address) record["structuralAddress"] = *clause.structural_address;
    if (clause.source_lines)
        record["sourceLines"] = {{"start", clause.source_lines->start},
                                 {"end", clause.source_lines->end}};
    if (clause.revision_hash) record["revisionHash"] = *clause.revision_hash;
    constexpr auto kModalities =
        std::to_array<std::string_view>({"must", "must-not", "should", "may", "descriptive"});
    if (clause.modality)
        record["modality"] = kModalities.at(static_cast<std::size_t>(*clause.modality));
    if (clause.domain_refs) record["domainRefs"] = *clause.domain_refs;
    if (clause.symbol_refs) record["symbolRefs"] = *clause.symbol_refs;
    if (clause.code_references) record["codeReferences"] = *clause.code_references;
    if (clause.provenance)
        record["provenance"] = {{"method", SpecClause::Provenance::kMethod},
                                {"sourceRevision", clause.provenance->source_revision}};
    if (clause.embedding) record["embedding"] = *clause.embedding;
    return record;
}

KnowledgeNode spec_node(const std::string& owner, const SpecClause& clause) {
    RevisionEvidence rev;
    if (clause.provenance)
        rev.source_revision = clause.provenance->source_revision;
    else if (clause.revision_hash)
        rev.source_revision = *clause.revision_hash;
    else
        rev.source_revision = scene_fingerprint({{"sourceFile", clause.source_file},
                                                 {"heading", clause.heading},
                                                 {"text", clause.text}});
    rev.content_fingerprint =
        clause.revision_hash ? *clause.revision_hash : scene_fingerprint(clause_record(clause));
    rev.source_path = clause.source_file;
    if (clause.source_lines)
        rev.source_range = SourceLines{clause.source_lines->start, clause.source_lines->end};
    Json data = {{"heading", clause.heading}, {"derivedOwner", owner}};
    if (clause.document_id) data["documentId"] = *clause.document_id;
    return {clause.id, KnowledgeNodeKind::SpecClause, {}, std::move(rev), std::move(data)};
}

// Keep earlier records owned by humans or another producer unchanged.
void append_link(SceneOutput& output, const KnowledgeGraph& state, const std::string& symbol_id,
                 const Link& link) {
    const auto& clause = *output.relations.clauses.at(link.to);
    const auto* existing = state.nodes.get(clause.id);
    if (existing && existing->kind != KnowledgeNodeKind::SpecClause)
        throw std::invalid_argument("spec link target " + clause.id + " is not a spec-clause node");
    if (!existing || (existing->data && existing->data->contains("derivedOwner") &&
                      existing->data->at("derivedOwner") == output.owner))
        output.graph.nodes.push_back(spec_node(output.owner, clause));
    const auto& index = output.relations.code_spec;
    const auto found = index.find({symbol_id, clause.id});
    if (found != index.end()) {
        const auto& data = found->second->evidence;
        if (!data || !data->contains("derivedOwner") || data->at("derivedOwner") != output.owner)
            return;
    }
    constexpr auto kEvidence =
        std::to_array<std::string_view>({"explicit", "structural", "semantic"});
    output.graph.edges.push_back(
        derived_edge(output.owner, Kind::CodeRelatesSpec, symbol_id, clause.id,
                     {{"linkEvidence", kEvidence.at(static_cast<std::size_t>(link.evidence))},
                      {"confidence", link.confidence},
                      {"ratified", link.ratified.value_or(false)}}));
}

// Require both a known clause and explicit or ratified evidence for the symbol.
void approved_links(SceneOutput& output, const SceneDerivationView& input,
                    const ReachedSymbol& reached, SortedIds& clauses) {
    if (!input.context.links) return;
    const auto& node = *reached.node;
    const auto absolute = normalized(node.source_range.file_path);
#ifdef _WIN32
    const auto path =
        node_path::win32::relative(input.context.repo_path, node.source_range.file_path);
#else
    const auto path =
        node_path::posix::relative(input.context.repo_path, node.source_range.file_path);
#endif
    if (!path) throw std::invalid_argument(std::string{node_path::to_string(path.error())});
    const auto relative = normalized(*path);
    for (const auto& link : *input.context.links) {
        if (link.evidence != LinkEvidence::Explicit && !link.ratified.value_or(false)) continue;
        if (!output.relations.clauses.contains(link.to)) continue;
        const auto from = normalized(link.from.value);
        if (from != node.id.value && from != absolute && from != relative) continue;
        append_link(output, input.knowledge_state, reached.symbol.symbol_id, link);
        clauses.insert(link.to);
    }
}
} // namespace

std::string scene_fingerprint(const Json& value) {
    const auto text = canonical_json(value);
    if (!text) throw std::invalid_argument(text.error().message);
    return sha256_digest(*text);
}

Json definition_json(const Seed& seed) {
    return {{"sceneId", seed.scene_id},
            {"nativeIdentity", seed.native_identity},
            {"identityBasis", identity_basis_name(seed.identity_basis)},
            {"label", seed.label},
            {"kind", seed.kind},
            {"origin", scene_origin_name(seed.origin)},
            {"sourceRevision", seed.source_revision},
            {"sourceAnchor", source_anchor_json(seed.source_anchor)},
            {"entryAnchorIds", seed.entry_anchor_ids},
            {"referenceKeys", seed.reference_keys},
            {"containsRefs", seed.contains_refs},
            {"transitionRefs", seed.transition_refs},
            {"aliases", seed.aliases},
            {"tombstone", seed.tombstone}};
}

// A seed may name itself as a reference, but two seeds cannot share a scene ID.
SceneRelations index_scene_relations(const SceneDerivationView& input) {
    SceneRelations index;
    std::set<std::string> ids;
    for (const auto& seed : input.definitions) {
        if (!ids.insert(seed.scene_id).second)
            throw std::invalid_argument("duplicate canonical scene identity: " + seed.scene_id);
        std::set<std::string> refs(seed.reference_keys.begin(), seed.reference_keys.end());
        refs.insert(seed.scene_id);
        for (const auto& key : refs) index.definitions[key].push_back(&seed);
    }
    if (input.context.spec_clauses) {
        for (const auto& clause : *input.context.spec_clauses) index.clauses[clause.id] = &clause;
    }
    for (const auto& [id, edge] : input.knowledge_state.edges) {
        if (edge.kind == Kind::CodeRelatesSpec) index.code_spec[{edge.from, edge.to}] = &edge;
    }
    return index;
}

std::vector<std::string> scene_references(const SceneRelations& relations, const Seed& source,
                                          const std::vector<std::string>& references) {
    SortedIds result;
    for (const auto& key : references) {
        const auto found = relations.definitions.find(key);
        if (found == relations.definitions.end()) continue;
        const auto* target = select_definition(source, key, found->second);
        if (target && !target->scene_id.empty() && target->scene_id != source.scene_id)
            result.insert(target->scene_id);
    }
    return {result.begin(), result.end()};
}

// Combine existing relations with approved links reached through this scene.
void collect_scene_links(SceneOutput& output, const SceneDerivationView& input,
                         CanonicalScene& scene, std::span<const ReachedSymbol> reached) {
    const SortedIds ids(scene.reached_code_symbol_ids.begin(), scene.reached_code_symbol_ids.end());
    SortedIds domains;
    SortedIds clauses;
    for (const auto& [id, edge] : input.knowledge_state.edges) {
        if (edge.kind == Kind::DomainOwnsCode && ids.contains(edge.to)) domains.insert(edge.from);
        if (edge.kind == Kind::CodeRelatesSpec && ids.contains(edge.from)) clauses.insert(edge.to);
    }
    for (const auto& item : reached) approved_links(output, input, item, clauses);
    scene.active_domain_ids.assign(domains.begin(), domains.end());
    scene.related_spec_clause_ids.assign(clauses.begin(), clauses.end());
}
} // namespace anatomia::knowledge::detail
