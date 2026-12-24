// Domain: domain-modeling
#pragma once

#include "common/types.hpp"
#include "knowledge/error.hpp"
#include "knowledge/scene/types.hpp"

#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::core {
struct AnalysisContext;
} // namespace anatomia::core
namespace anatomia::screens {
struct ScreenGraph;
} // namespace anatomia::screens

namespace anatomia::knowledge {

// Collect candidate identities in priority order with a source-based fallback.
struct SceneIdentityInput {
    std::string project_id;
    OptionalNullable<std::string> native_id;
    OptionalNullable<std::string> explicit_id;
    OptionalNullable<std::string> route_id;
    OptionalNullable<std::string> qualified_entry;
    std::string source_identity;
};

// Select the first nonblank identity and retain the basis used to derive the scene ID.
[[nodiscard]] KnowledgeResult<SceneIdentity> resolve_scene_identity(
    const SceneIdentityInput& input);
// Convert static screens to revision-bound seeds and disambiguate shared routes.
[[nodiscard]] KnowledgeResult<std::vector<SceneDefinitionSeed>> inventory_screen_scenes(
    std::string_view project_id, const core::AnalysisContext& ctx,
    const screens::ScreenGraph& graph, std::string_view source_revision);
// Keep identities and tombstones across successive discovery runs.
[[nodiscard]] std::vector<SceneDefinitionSeed> reconcile_scene_inventory(
    std::span<const SceneDefinitionSeed> previous, std::span<const SceneDefinitionSeed> current);
// Recover previous definitions from the saved projection for reconciliation.
[[nodiscard]] std::vector<SceneDefinitionSeed> inventory_from_manifest(
    const SceneManifest& manifest);

} // namespace anatomia::knowledge
