#include "knowledge/scene/reader.hpp"

#include "knowledge/manifest.hpp"
#include "knowledge/persistence.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/text.hpp>

#include <map>
#include <set>

namespace anatomia::knowledge {
namespace {
using Reasons = std::vector<std::string>;
// Evaluate supplied criteria in wire order, preserving explicit null as a head check.
Reasons stale_reasons(const SceneManifest& manifest, const SceneManifestExpectation& expected) {
    Reasons reasons;
    if (expected.project_id && manifest.project_id != *expected.project_id)
        reasons.emplace_back("project-id-mismatch");
    const auto* head = std::get_if<std::string>(&expected.knowledge_head);
    if (std::holds_alternative<std::nullptr_t>(expected.knowledge_head) ||
        (head && *head != manifest.knowledge_head))
        reasons.emplace_back("knowledge-head-mismatch");
    if (expected.source_revision && *expected.source_revision != manifest.source_revision)
        reasons.emplace_back("source-revision-mismatch");
    if (expected.definition_fingerprint &&
        *expected.definition_fingerprint != manifest.definition_fingerprint)
        reasons.emplace_back("definition-fingerprint-mismatch");
    return reasons;
}

// Keep annotations and matching observations separate from the stored projection.
KnowledgeStatus overlay_scenes(SceneInspection& result,
                               std::span<const SceneAnnotation> annotations,
                               std::span<const SceneObservation> observations) {
    std::map<std::string, SceneAnnotation> by_id;
    for (const auto& annotation : annotations) {
        auto checked = validate_scene_annotation(annotation);
        if (!checked) return Unexpected{checked.error()};
        by_id.insert_or_assign(checked->scene_id, *checked);
    }
    std::set<std::string> known;
    for (const auto& scene : result.manifest.scenes) {
        known.insert(scene.id);
        SceneInspection::Scene item{scene, std::nullopt};
        if (const auto found = by_id.find(scene.id); found != by_id.end())
            item.annotation = found->second;
        result.scenes.push_back(std::move(item));
    }
    for (const auto& obs : observations) {
        if (obs.scene_id && known.contains(*obs.scene_id)) result.observations.push_back(obs);
    }
    return std::monostate{};
}
} // namespace

KnowledgeResult<SceneAnnotation> validate_scene_annotation(const SceneAnnotation& value) noexcept {
    try {
        SceneAnnotation checked = value;
        checked.scene_id = lapilli::text::js_trim(value.scene_id);
        if (checked.scene_id.empty())
            return detail::knowledge_failure(KnowledgeError::InvalidInput,
                                             "scene annotation requires sceneId");
        return checked;
    } catch (const std::exception& ex) {
        return detail::knowledge_failure(KnowledgeError::InvalidInput, ex.what());
    }
}

// Reject authoritative fields before converting to the narrower editable type.
KnowledgeResult<SceneAnnotation> validate_scene_annotation(const Json& value) noexcept {
    try {
        if (value.is_object()) {
            for (const auto& [key, item] : value.items()) {
                if (key != "sceneId" && key != "label" && key != "description" &&
                    key != "reviewNote")
                    return detail::knowledge_failure(
                        KnowledgeError::InvalidInput,
                        "scene annotation cannot override authoritative field " + key);
            }
        }
        if (!value.contains("sceneId") || value.at("sceneId").is_null())
            return detail::knowledge_failure(KnowledgeError::InvalidInput,
                                             "scene annotation requires sceneId");
        if (!value.at("sceneId").is_string())
            return detail::knowledge_failure(KnowledgeError::InvalidInput,
                                             "value.sceneId?.trim is not a function");
        SceneAnnotation annotation;
        value.at("sceneId").get_to(annotation.scene_id);
        annotation.label = detail::optional_text(value, "label");
        annotation.description = detail::optional_text(value, "description");
        annotation.review_note = detail::optional_text(value, "reviewNote");
        return validate_scene_annotation(annotation);
    } catch (const std::exception& ex) {
        return detail::knowledge_failure(KnowledgeError::InvalidInput, ex.what());
    }
}

KnowledgeResult<SceneInspection> read_scene_manifest(
    std::string_view manifest_path, const SceneManifestExpectation& expectation,
    std::span<const SceneAnnotation> annotations,
    std::span<const SceneObservation> observations) noexcept {
    try {
        const auto bytes = detail::read_optional(lapilli::fs::from_utf8(manifest_path));
        if (!bytes)
            return detail::knowledge_failure(
                KnowledgeError::Missing,
                "ENOENT: no such file or directory, open '" + std::string{manifest_path} + "'");
        SceneInspection result;
        result.manifest = detail::decode_scene_manifest(detail::manifest_json(*bytes));
        result.stale_reasons = stale_reasons(result.manifest, expectation);
        result.stale = !result.stale_reasons.empty();
        const auto status = overlay_scenes(result, annotations, observations);
        if (!status) return Unexpected{status.error()};
        return result;
    } catch (const std::filesystem::filesystem_error& ex) {
        return detail::knowledge_failure(KnowledgeError::Io, ex.what());
    } catch (const std::exception& ex) {
        return detail::knowledge_failure(KnowledgeError::InvalidInput, ex.what());
    }
}
} // namespace anatomia::knowledge
