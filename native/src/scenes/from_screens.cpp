#include "scenes/from_screens.hpp"

#include "integral/scene.hpp"
#include "screens/types.hpp"

#include <lapilli/text.hpp>

#include <array>
#include <map>
#include <set>

namespace anatomia::scenes {
namespace {
std::string unique_scene_id(const screens::ScreenNode& screen, std::size_t count,
                            const std::set<std::string>& used) {
    if (count <= 1 && !used.contains(screen.name)) return screen.name;
    constexpr auto kKinds = std::to_array<std::string_view>(
        {"page", "view", "panel", "dialog", "menu", "hud", "scene"});
    auto suffix = screen.file;
    if (suffix.empty()) suffix = screen.route.value_or("");
    if (suffix.empty()) suffix = kKinds.at(static_cast<std::size_t>(screen.kind));
    const auto candidate = screen.name + "@" + suffix;
    if (!used.contains(candidate)) return candidate;
    std::size_t index = 2;
    while (used.contains(candidate + "#" + std::to_string(index))) ++index;
    return candidate + "#" + std::to_string(index);
}
} // namespace

ScreenSceneIds assign_scene_ids(const screens::ScreenGraph& graph) {
    std::map<std::string, std::size_t> counts;
    for (const auto& item : graph.screens) ++counts[item.name];
    ScreenSceneIds ids;
    std::set<std::string> used;
    for (const auto& item : graph.screens) {
        const auto id = unique_scene_id(item, counts.at(item.name), used);
        used.insert(id);
        ids.set(&item, id);
    }
    return ids;
}
std::vector<integral::SceneRef> scenes_from_screen_graph(const screens::ScreenGraph& graph) {
    const auto ids = assign_scene_ids(graph);
    std::vector<integral::SceneRef> result;
    for (const auto& screen : graph.screens) {
        auto label = screen.name;
        if (screen.route && !screen.route->empty()) label += " (" + *screen.route + ")";
        const std::set<std::string, lapilli::text::JsLess> domains(screen.domains.begin(),
                                                                   screen.domains.end());
        result.push_back({*ids.get(&screen), std::move(label), {domains.begin(), domains.end()}});
    }
    return result;
}
} // namespace anatomia::scenes
