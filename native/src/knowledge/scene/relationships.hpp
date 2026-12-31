#pragma once

#include "knowledge/derived.hpp"
#include "knowledge/scene/derive.hpp"

#include <map>

namespace anatomia::knowledge::detail {

// Lookup tables borrow the definitions, clauses and graph for one derivation.
struct SceneRelations {
    std::map<std::string, std::vector<const SceneDefinitionSeed*>> definitions;
    std::map<std::string, const SpecClause*> clauses;
    std::map<std::pair<std::string, std::string>, const KnowledgeEdge*> code_spec;
};
// Bind each reached source node to the symbol emitted for it.
struct ReachedSymbol {
    const CodeNode* node = nullptr;
    AnalyzedCodeSymbolEvidence symbol;
};
// Collect output records and ownership for this analysis snapshot.
struct SceneOutput {
    std::string owner;
    CanonicalSceneGraph graph;
    SceneRelations relations;
};
// Hash the canonical encoding, including arrays in the caller's original order.
[[nodiscard]] std::string scene_fingerprint(const Json& value);
// Encode the full inventory before converting its references to IDs.
[[nodiscard]] Json definition_json(const SceneDefinitionSeed& seed);
// Reject duplicate IDs before deriving relationships.
[[nodiscard]] SceneRelations index_scene_relations(const SceneDerivationView& input);
// Resolve references deterministically, requiring a unique nearest candidate in a tie.
[[nodiscard]] std::vector<std::string> scene_references(const SceneRelations& relations,
                                                        const SceneDefinitionSeed& source,
                                                        const std::vector<std::string>& references);
// Merge existing graph relations and approved links without replacing another owner's records.
void collect_scene_links(SceneOutput& output, const SceneDerivationView& input,
                         CanonicalScene& scene, std::span<const ReachedSymbol> reached);
} // namespace anatomia::knowledge::detail
