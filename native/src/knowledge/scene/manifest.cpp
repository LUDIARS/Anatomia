#include "knowledge/manifest.hpp"

namespace anatomia::knowledge::detail {
namespace {
constexpr auto kOrigins =
    std::to_array<std::string_view>({"static-code", "engine-asset", "route", "workflow"});
constexpr auto kBasis = std::to_array<std::string_view>(
    {"native-id", "explicit-id", "route-id", "qualified-entry", "source-fallback"});

SceneSourceAnchor decode_anchor(const Json& value) {
    return {value.at("path").get_ref<const std::string&>(), manifest_index(value.at("startLine")),
            manifest_index(value.at("endLine")), value.at("detector").get_ref<const std::string&>(),
            value.at("reason").get_ref<const std::string&>()};
}
} // namespace
Json source_anchor_json(const SceneSourceAnchor& source) {
    return {{"path", source.path},
            {"startLine", source.start_line},
            {"endLine", source.end_line},
            {"detector", source.detector},
            {"reason", source.reason}};
}

namespace {
CanonicalScene decode_scene(const Json& value) {
    CanonicalScene scene;
    value.at("id").get_to(scene.id);
    value.at("nativeIdentity").get_to(scene.native_identity);
    value.at("referenceKeys").get_to(scene.reference_keys);
    value.at("label").get_to(scene.label);
    value.at("kind").get_to(scene.kind);
    scene.origin = manifest_enum<SceneDefinitionOrigin>(value.at("origin"), kOrigins);
    value.at("sourceRevision").get_to(scene.source_revision);
    scene.identity_basis = manifest_enum<SceneIdentity::Basis>(value.at("identityBasis"), kBasis);
    scene.source_anchor = decode_anchor(value.at("sourceAnchor"));
    value.at("aliases").get_to(scene.aliases);
    value.at("tombstone").get_to(scene.tombstone);
    value.at("entryCodeSymbolIds").get_to(scene.entry_code_symbol_ids);
    value.at("reachedCodeSymbolIds").get_to(scene.reached_code_symbol_ids);
    value.at("activeDomainIds").get_to(scene.active_domain_ids);
    value.at("relatedSpecClauseIds").get_to(scene.related_spec_clause_ids);
    value.at("containedSceneIds").get_to(scene.contained_scene_ids);
    value.at("transitionSceneIds").get_to(scene.transition_scene_ids);
    if (!value.at("elements").is_array())
        throw std::invalid_argument("scene elements must be an array");
    for (const auto& item : value.at("elements")) {
        CanonicalSceneElement element;
        item.at("id").get_to(element.id);
        item.at("label").get_to(element.label);
        element.source_anchor = decode_anchor(item.at("sourceAnchor"));
        item.at("realizedByCodeSymbolIds").get_to(element.realized_by_code_symbol_ids);
        scene.elements.push_back(std::move(element));
    }
    return scene;
}

} // namespace
Json scene_json(const CanonicalScene& scene) {
    Json elements = Json::array();
    for (const auto& item : scene.elements) {
        elements.push_back({{"id", item.id},
                            {"label", item.label},
                            {"sourceAnchor", source_anchor_json(item.source_anchor)},
                            {"realizedByCodeSymbolIds", item.realized_by_code_symbol_ids}});
    }
    return {{"id", scene.id},
            {"nativeIdentity", scene.native_identity},
            {"referenceKeys", scene.reference_keys},
            {"label", scene.label},
            {"kind", scene.kind},
            {"origin", scene_origin_name(scene.origin)},
            {"sourceRevision", scene.source_revision},
            {"identityBasis", identity_basis_name(scene.identity_basis)},
            {"sourceAnchor", source_anchor_json(scene.source_anchor)},
            {"aliases", scene.aliases},
            {"tombstone", scene.tombstone},
            {"entryCodeSymbolIds", scene.entry_code_symbol_ids},
            {"reachedCodeSymbolIds", scene.reached_code_symbol_ids},
            {"activeDomainIds", scene.active_domain_ids},
            {"relatedSpecClauseIds", scene.related_spec_clause_ids},
            {"containedSceneIds", scene.contained_scene_ids},
            {"transitionSceneIds", scene.transition_scene_ids},
            {"elements", std::move(elements)}};
}
std::string_view scene_origin_name(SceneDefinitionOrigin value) {
    return kOrigins.at(static_cast<std::size_t>(value));
}
std::string_view identity_basis_name(SceneIdentity::Basis value) {
    return kBasis.at(static_cast<std::size_t>(value));
}
// Report the first envelope error before inspecting individual scene records.
SceneManifest decode_scene_manifest(const Json& value) {
    if (!value.is_object()) throw std::invalid_argument("scene manifest must be an object");
    if (!value.contains("schemaVersion") ||
        value.at("schemaVersion") != SceneManifest::kSchemaVersion ||
        !value.contains("projectionSchema") ||
        value.at("projectionSchema") != SceneManifest::kProjectionSchema)
        throw std::invalid_argument("scene manifest schema is unsupported");
    for (auto key : {"projectId", "knowledgeHead", "sourceRevision", "definitionFingerprint"}) {
        if (!value.contains(key) || !value.at(key).is_string() || value.at(key) == "")
            throw std::invalid_argument("scene manifest metadata is incomplete");
    }
    if (!value.contains("scenes") || !value.at("scenes").is_array())
        throw std::invalid_argument("scene manifest scenes must be an array");
    SceneManifest manifest;
    value.at("projectId").get_to(manifest.project_id);
    value.at("knowledgeHead").get_to(manifest.knowledge_head);
    value.at("sourceRevision").get_to(manifest.source_revision);
    value.at("definitionFingerprint").get_to(manifest.definition_fingerprint);
    for (const auto& item : value.at("scenes")) manifest.scenes.push_back(decode_scene(item));
    return manifest;
}

Json scene_manifest_json(const SceneManifest& manifest) {
    Json scenes = Json::array();
    for (const auto& scene : manifest.scenes) scenes.push_back(scene_json(scene));
    return {{"schemaVersion", SceneManifest::kSchemaVersion},
            {"projectionSchema", SceneManifest::kProjectionSchema},
            {"projectId", manifest.project_id},
            {"knowledgeHead", manifest.knowledge_head},
            {"sourceRevision", manifest.source_revision},
            {"definitionFingerprint", manifest.definition_fingerprint},
            {"scenes", std::move(scenes)}};
}
} // namespace anatomia::knowledge::detail
