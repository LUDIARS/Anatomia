// Domain: domain-modeling
#pragma once

#include "knowledge/error.hpp"
#include "knowledge/scene/types.hpp"

#include <span>
#include <string_view>

namespace anatomia::core {
struct AnalysisContext;
} // namespace anatomia::core

namespace anatomia::knowledge {

// Borrow the caller's analyzed context, scene definitions and knowledge state through derivation.
struct SceneDerivationView {
    std::string_view project_id;
    std::string_view source_revision;
    const core::AnalysisContext& context;
    std::span<const SceneDefinitionSeed> definitions;
    const KnowledgeGraph& knowledge_state;
};

// Resolve scene references and symbol reachability into canonical nodes and edges.
[[nodiscard]] KnowledgeResult<CanonicalSceneGraph> derive_canonical_scene_graph(
    const SceneDerivationView& input);

} // namespace anatomia::knowledge
