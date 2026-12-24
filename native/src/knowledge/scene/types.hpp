// Domain: domain-modeling
#pragma once

#include "common/types.hpp"
#include "knowledge/error.hpp"
#include "knowledge/types.hpp"

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::project {
struct Project;
} // namespace anatomia::project

namespace anatomia::knowledge {

enum class SceneDefinitionOrigin { StaticCode, EngineAsset, Route, Workflow };

// Retain the detector's source location and reason for recognizing the scene.
struct SceneSourceAnchor {
    std::string path;
    std::size_t start_line = 0;
    std::size_t end_line = 0;
    std::string detector;
    std::string reason;
};

// Connect a canonical identifier to the native value and the selection rule.
struct SceneIdentity {
    enum class Basis { NativeId, ExplicitId, RouteId, QualifiedEntry, SourceFallback };
    std::string scene_id;
    std::string native_identity;
    Basis identity_basis = Basis::SourceFallback;
};

// Preserve the references and entry anchors needed before graph resolution.
struct SceneDefinitionSeed : SceneIdentity {
    std::string label;
    std::string kind;
    SceneDefinitionOrigin origin{};
    std::string source_revision;
    SceneSourceAnchor source_anchor;
    std::vector<std::string> entry_anchor_ids;
    std::vector<std::string> reference_keys;
    std::vector<std::string> contains_refs;
    std::vector<std::string> transition_refs;
    std::vector<std::string> aliases;
    bool tombstone = false;
};

// Inspection-only data. Neither the canonical graph nor its serialized manifest owns observations.
struct SceneObservation {
    struct FrameRange {
        double start = 0;
        double end = 0;
    };
    std::string observation_id;
    std::string trace_revision;
    std::optional<std::string> scene_id;
    std::vector<std::string> observed_anchor_ids;
    std::optional<FrameRange> frame_range;
    double confidence = 0;
    std::optional<std::string> provisional_diagnostic;
};

// Tie an individual scene element to the code symbols realizing it.
struct CanonicalSceneElement {
    std::string id;
    std::string label;
    SceneSourceAnchor source_anchor;
    std::vector<std::string> realized_by_code_symbol_ids;
};

// Store resolved transitions, containment and reachable code with the scene's identity.
struct CanonicalScene {
    std::string id;
    std::string native_identity;
    std::vector<std::string> reference_keys;
    std::string label;
    std::string kind;
    SceneDefinitionOrigin origin{};
    std::string source_revision;
    SceneIdentity::Basis identity_basis = SceneIdentity::Basis::SourceFallback;
    SceneSourceAnchor source_anchor;
    std::vector<std::string> aliases;
    bool tombstone = false;
    std::vector<std::string> entry_code_symbol_ids;
    std::vector<std::string> reached_code_symbol_ids;
    std::vector<std::string> active_domain_ids;
    std::vector<std::string> related_spec_clause_ids;
    std::vector<std::string> contained_scene_ids;
    std::vector<std::string> transition_scene_ids;
    std::vector<CanonicalSceneElement> elements;
};

// Group the derived scene inventory and log records for a source revision.
struct CanonicalSceneGraph {
    static constexpr int kSchemaVersion = 1;
    std::string project_id;
    std::string source_revision;
    std::string definition_fingerprint;
    std::vector<CanonicalScene> scenes;
    std::vector<KnowledgeNode> nodes;
    std::vector<KnowledgeEdge> edges;
};

// Persist the projected scenes with the head and fingerprint used to detect staleness.
struct SceneManifest {
    static constexpr int kSchemaVersion = 1;
    static constexpr int kProjectionSchema = 1;
    std::string project_id;
    std::string knowledge_head;
    std::string source_revision;
    std::string definition_fingerprint;
    std::vector<CanonicalScene> scenes;
};

// Keep manually supplied text separate from derived identity and relationships.
struct SceneAnnotation {
    std::string scene_id;
    std::optional<std::string> label;
    std::optional<std::string> description;
    std::optional<std::string> review_note;
};

// Expose the annotated projection, runtime observations and reasons to refresh it.
struct SceneInspection {
    struct Scene : CanonicalScene {
        std::optional<SceneAnnotation> annotation;
    };
    SceneManifest manifest;
    std::vector<Scene> scenes;
    std::vector<SceneObservation> observations;
    bool stale = false;
    std::vector<std::string> stale_reasons;
};

// Locate the project log and the generated scene manifest under their shared write root.
struct SceneKnowledgePaths {
    std::string write_root;
    std::string knowledge_log_path;
    std::string generated_root;
    std::string manifest_path;
};

// Omit any freshness criterion that the caller cannot supply.
struct SceneManifestExpectation {
    std::optional<std::string> project_id;
    // Missing skips the check. Explicit null requires an empty log.
    OptionalNullable<std::string> knowledge_head;
    std::optional<std::string> source_revision;
    std::optional<std::string> definition_fingerprint;
};

// Function types describe the scene reader contract without defining a reader.
using ResolveSceneKnowledgePaths = KnowledgeResult<SceneKnowledgePaths>(const project::Project&);
using ComputeSceneSourceRevision = KnowledgeResult<std::string>(const project::Project&) noexcept;
using ReadProjectSceneInspection =
    KnowledgeResult<SceneInspection>(const project::Project&) noexcept;
using ValidateSceneAnnotationJson = KnowledgeResult<SceneAnnotation>(const Json&) noexcept;
using ValidateSceneAnnotation = KnowledgeResult<SceneAnnotation>(const SceneAnnotation&) noexcept;
using ReadSceneAnnotations =
    KnowledgeResult<std::vector<SceneAnnotation>>(std::string_view) noexcept;
using ReadSceneManifest = KnowledgeResult<SceneInspection>(
    std::string_view, const SceneManifestExpectation&, std::span<const SceneAnnotation>,
    std::span<const SceneObservation>) noexcept;

} // namespace anatomia::knowledge
