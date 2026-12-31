#include "scenes/json.hpp"

#include "knowledge/json.hpp"
#include "screens/types.hpp"

#include <lapilli/ordered.hpp>

#include <array>
#include <set>

namespace anatomia::scenes {
namespace {
constexpr auto kKinds =
    std::to_array<std::string_view>({"page", "view", "panel", "dialog", "menu", "hud", "scene"});
constexpr auto kStacks = std::to_array<std::string_view>({"web", "unity", "native"});

// Map keys compare by type and value, and every object is a key of its own.
std::string map_key(const Json& scene, std::size_t position) {
    if (!scene.contains("id")) return "undefined";
    const auto& id = scene.at("id");
    if (id.is_structured()) return "#" + std::to_string(position);
    return id.is_string() ? "s" + id.get<std::string>() : lapilli::json::stringify(id);
}

// createSceneModel() iterates the domains of each scene. Strings are iterable too.
bool iterable_domains(const Json& scene) {
    if (!scene.is_object() || !scene.contains("domains")) return false;
    return scene.at("domains").is_array() || scene.at("domains").is_string();
}
} // namespace

Json encode(const DerivedScene& scene) {
    Json row{{"id", scene.id}};
    if (scene.label) row["label"] = *scene.label;
    row["domains"] = scene.domains;
    row["file"] = scene.file;
    row["kind"] = kKinds.at(static_cast<std::size_t>(scene.kind));
    row["stack"] = kStacks.at(static_cast<std::size_t>(scene.stack));
    if (scene.route) row["route"] = *scene.route;
    row["directDomains"] = scene.direct_domains;
    row["entryFunctions"] = scene.entry_functions;
    row["reachedFunctions"] = scene.reached_functions;
    row["transitions"] = scene.transitions;
    return row;
}

Json encode(const DerivedSceneGraph& graph) {
    auto scenes = Json::array();
    for (const auto& scene : graph.scenes) scenes.push_back(encode(scene));
    return {{"version", DerivedSceneGraph::kVersion},
            {"scenes", std::move(scenes)},
            {"summary",
             {{"total", graph.summary.total},
              {"withEntries", graph.summary.with_entries},
              {"transitions", graph.summary.transitions},
              {"domainsCovered", graph.summary.domains_covered}}}};
}

SceneResult<Json> scene_layers_json(const DerivedSceneGraph& derived, const Json& manual) {
    lapilli::OrderedMap<std::string, Json> merged;
    for (const auto& scene : derived.scenes) merged.set("s" + scene.id, encode(scene));
    std::size_t position = 0;
    for (const auto& scene : manual) {
        if (scene.is_null())
            return Unexpected{SceneFailure{SceneError::InvalidInput,
                                           "Cannot read properties of null (reading 'id')"}};
        merged.set(map_key(scene, position++), scene);
    }
    auto rows = Json::array();
    for (const auto& [key, scene] : merged) {
        if (!iterable_domains(scene))
            return Unexpected{SceneFailure{SceneError::InvalidInput, "s.domains is not iterable"}};
        rows.push_back(scene);
    }
    return Json{{"derived", encode(derived)}, {"manual", manual}, {"merged", std::move(rows)}};
}

Json compatibility_json(const knowledge::SceneInspection& inspection) {
    std::size_t entries = 0;
    std::size_t transitions = 0;
    std::set<std::string> domains;
    for (const auto& scene : inspection.scenes) {
        if (!scene.entry_code_symbol_ids.empty()) ++entries;
        transitions += scene.transition_scene_ids.size();
        domains.insert(scene.active_domain_ids.begin(), scene.active_domain_ids.end());
    }
    auto merged = Json::array();
    for (const auto& scene : inspection.scenes) {
        if (scene.tombstone) continue;
        merged.push_back(
            {{"id", scene.id},
             {"label",
              scene.annotation && scene.annotation->label ? *scene.annotation->label : scene.label},
             {"domains", scene.active_domain_ids}});
    }
    return {{"derived",
             {{"version", 1},
              {"scenes", knowledge::encode(inspection).at("scenes")},
              {"summary",
               {{"total", inspection.scenes.size()},
                {"withEntries", entries},
                {"transitions", transitions},
                {"domainsCovered", domains.size()}}}}},
            {"manual", Json::array()},
            {"merged", std::move(merged)}};
}

} // namespace anatomia::scenes
