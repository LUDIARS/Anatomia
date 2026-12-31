#include "scenes/canonical.hpp"

#include "integral/scene.hpp"
#include "scenes/store.hpp"

namespace anatomia::scenes {
integral::SceneModel scene_model_from_inspection(const knowledge::SceneInspection& inspection) {
    std::vector<integral::SceneRef> scenes;
    for (const auto& scene : inspection.scenes) {
        if (scene.tombstone) continue;
        const auto label =
            scene.annotation ? scene.annotation->label.value_or(scene.label) : scene.label;
        scenes.push_back({scene.id, label, scene.active_domain_ids});
    }
    return integral::create_scene_model(std::move(scenes));
}
integral::SceneModel merge_scene_model(std::span<const integral::SceneRef> manual,
                                       std::span<const integral::SceneRef> discovered_scenes) {
    lapilli::OrderedMap<std::string, integral::SceneRef> by_id;
    for (const auto& scene : discovered_scenes) by_id.set(scene.id, scene);
    for (const auto& scene : manual) by_id.set(scene.id, scene);
    std::vector<integral::SceneRef> scenes;
    for (const auto& item : by_id) scenes.push_back(item.second);
    return integral::create_scene_model(std::move(scenes));
}
} // namespace anatomia::scenes
