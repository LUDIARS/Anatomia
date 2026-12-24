#pragma once

#include "knowledge/scene/types.hpp"

namespace anatomia::knowledge {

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
