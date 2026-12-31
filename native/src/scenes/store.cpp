#include "scenes/store.hpp"

#include "common/js/node_path.hpp"
#include "integral/scene.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/json.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <array>

namespace anatomia::scenes {
namespace {
using Scenes = std::vector<integral::SceneRef>;

Json scene_record(const integral::SceneRef& scene) {
    Json item = {{"id", scene.id}};
    if (scene.label) item["label"] = *scene.label;
    item["domains"] = scene.domains;
    return item;
}
} // namespace

std::string_view to_string(SceneError error) noexcept {
    constexpr auto kNames = std::to_array<std::string_view>({"Io", "InvalidInput", "Analysis"});
    const auto index = static_cast<std::size_t>(error);
    return index < kNames.size() ? kNames[index] : "Unknown";
}
std::string scenes_path(std::string_view repo_path, std::string_view project) {
    const auto child = "spec/data/" + std::string{project} + ".scenes.json";
#ifdef _WIN32
    return node_path::win32::join(repo_path, child);
#else
    return node_path::posix::join(repo_path, child);
#endif
}

Json load_scene_records(std::string_view repo_path, std::string_view project) noexcept {
    try {
        const auto path = lapilli::fs::from_utf8(scenes_path(repo_path, project));
        constexpr std::size_t kMaxFile = 0x1fffffe8;
        const auto text =
            lapilli::text::sanitize_utf8(lapilli::fs::read_file_or_throw(path, kMaxFile));
        auto doc = lapilli::json::parse(
            text, lapilli::json::JsonLimits{.max_bytes = text.size(), .max_elements = text.size()});
        if (doc.is_object() && doc.contains("version") && doc.at("version") == 1 &&
            doc.contains("scenes") && doc.at("scenes").is_array())
            return std::move(doc.at("scenes"));
        return Json::array();
    } catch (const std::exception&) {
        // An unreadable or malformed manual store is an empty collection for the legacy view.
        return Json::array();
    }
}

SceneResult<Scenes> load_scenes(std::string_view repo_path, std::string_view project) noexcept {
    try {
        Scenes scenes;
        for (const auto& record : load_scene_records(repo_path, project)) {
            integral::SceneRef scene;
            record.at("id").get_to(scene.id);
            if (record.contains("label"))
                scene.label = record.at("label").get_ref<const std::string&>();
            record.at("domains").get_to(scene.domains);
            scenes.push_back(std::move(scene));
        }
        return scenes;
    } catch (const std::exception&) {
        return Scenes{};
    }
}

SceneResult<std::monostate> save_scenes(std::string_view repo_path, std::string_view project,
                                        std::span<const integral::SceneRef> scenes) noexcept {
    try {
        Scenes sorted{scenes.begin(), scenes.end()};
        std::stable_sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) {
            return lapilli::text::js_compare(a.id, b.id) < 0;
        });
        Json doc = {{"version", 1}, {"project", project}, {"scenes", Json::array()}};
        for (const auto& scene : sorted) doc["scenes"].push_back(scene_record(scene));
        const auto path = lapilli::fs::from_utf8(scenes_path(repo_path, project));
        lapilli::fs::write_file(path, lapilli::json::stringify(doc, 2) + "\n");
        return std::monostate{};
    } catch (const std::exception& ex) {
        return Unexpected{SceneFailure{SceneError::Io, ex.what()}};
    }
}
} // namespace anatomia::scenes
