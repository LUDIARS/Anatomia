#pragma once

#include "common/types.hpp"
#include "knowledge/error.hpp"
#include "knowledge/scene/types.hpp"

#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::knowledge {

// Omit any freshness criterion that the caller cannot supply.
struct SceneManifestExpectation {
    std::optional<std::string> project_id;
    // Missing skips the check. Explicit null requires an empty log.
    OptionalNullable<std::string> knowledge_head;
    std::optional<std::string> source_revision;
    std::optional<std::string> definition_fingerprint;
};

// Keep all untrusted keys until validation so an attempted identity override is visible.
[[nodiscard]] KnowledgeResult<SceneAnnotation> validate_scene_annotation(
    const Json& value) noexcept;
// Validate the editable fields on an already decoded scene annotation.
[[nodiscard]] KnowledgeResult<SceneAnnotation> validate_scene_annotation(
    const SceneAnnotation& value) noexcept;
// Load and validate the annotation collection under the supplied root.
[[nodiscard]] KnowledgeResult<std::vector<SceneAnnotation>> read_scene_annotations(
    std::string_view annotation_root) noexcept;
// Check projection freshness and overlay annotations and observations for inspection.
[[nodiscard]] KnowledgeResult<SceneInspection> read_scene_manifest(
    std::string_view manifest_path,
    const SceneManifestExpectation& expectation = SceneManifestExpectation{},
    std::span<const SceneAnnotation> annotations = std::span<const SceneAnnotation>{},
    std::span<const SceneObservation> observations = std::span<const SceneObservation>{}) noexcept;

} // namespace anatomia::knowledge
