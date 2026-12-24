// Domain: domain-modeling
#pragma once

#include "knowledge/error.hpp"
#include "knowledge/migration/types.hpp"

#include <memory>
#include <span>
#include <string>
#include <vector>

namespace anatomia::project {
struct Project;
} // namespace anatomia::project
namespace anatomia::domains {
struct DomainDef;
namespace retune {
struct Taxonomy;
} // namespace retune
} // namespace anatomia::domains
namespace anatomia::screens {
struct ScreenGraph;
} // namespace anatomia::screens
namespace anatomia::integral {
struct SceneRef;
} // namespace anatomia::integral

namespace anatomia::knowledge {

// Pair each legacy definition with its source and collect import conflicts.
struct LegacyInventoryData {
    struct Domain {
        std::shared_ptr<const anatomia::domains::DomainDef> definition;
        std::string path;
    };
    std::vector<LegacyArtifactInventory> artifacts;
    std::vector<Domain> domains;
    std::shared_ptr<const anatomia::domains::retune::Taxonomy> taxonomy;
    std::shared_ptr<const anatomia::screens::ScreenGraph> screens;
    std::vector<integral::SceneRef> manual_scenes;
    std::vector<LegacyMigrationConflict> conflicts;
};

// Read legacy ontology, taxonomy, screen and manual scene files without modifying them.
[[nodiscard]] KnowledgeResult<LegacyInventoryData> inventory_legacy_knowledge(
    const project::Project& project) noexcept;
// Fingerprint ordered artifact records to detect changes between preview and approval.
[[nodiscard]] KnowledgeResult<std::string> legacy_inventory_fingerprint(
    std::span<const LegacyArtifactInventory> inventory);

} // namespace anatomia::knowledge
