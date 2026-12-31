#include "web_cache/scene_view.hpp"

#include "knowledge/scene/types.hpp"
#include "screens/types.hpp"
#include "web_cache/json.hpp"

#include <lapilli/ordered.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <array>
#include <unordered_map>
#include <utility>

namespace anatomia::web_cache {
namespace {
constexpr std::array<std::string_view, 3> kStacks{"web", "unity", "native"};
constexpr std::array<std::string_view, 7> kKinds{"page", "view", "panel", "dialog",
                                                 "menu", "hud",  "scene"};

bool is_slash(char c) { return c == '/' || c == '\\'; }

// The local overlay serves captures. A source anchor must not start a request to anywhere else.
bool is_local_capture(std::string_view path) {
    const auto lower = lapilli::text::ascii_lower(path);
    constexpr std::array<std::string_view, 4> kExtensions{".png", ".jpg", ".jpeg", ".webp"};
    if (std::ranges::none_of(kExtensions,
                             [&](std::string_view suffix) { return lower.ends_with(suffix); }))
        return false;
    if (lower.starts_with("http:") || lower.starts_with("https:") || is_slash(lower.front()))
        return false;
    if (lower.size() > 2 && lower[0] >= 'a' && lower[0] <= 'z' && lower[1] == ':' &&
        is_slash(lower[2]))
        return false;
    for (std::string_view rest = lower;;) {
        const auto end = rest.find_first_of("/\\");
        if (rest.substr(0, end) == "..") return false;
        if (end == std::string_view::npos) return true;
        rest.remove_prefix(end + 1);
    }
}

Json wireframe(const screens::ScreenNode& screen) {
    auto nodes = Json::array();
    nodes.push_back({{"id", screen.name},
                     {"label", screen.name},
                     {"kind", kKinds.at(static_cast<std::size_t>(screen.kind))}});
    for (const auto& id : screen.contains)
        nodes.push_back({{"id", id}, {"label", id}, {"kind", "contained"}});
    return {{"nodes", std::move(nodes)}, {"transitions", screen.navigates_to}};
}

using Programs =
    std::unordered_map<std::string_view, const knowledge::BusinessDomainCorrespondence*>;

Json encode_scene(const knowledge::SceneInspection::Scene& scene,
                  const screens::ScreenGraph& screens, const Programs& programs) {
    const auto screen = std::ranges::find_if(screens.screens, [&](const auto& candidate) {
        return candidate.name == scene.native_identity ||
               std::ranges::find(scene.reference_keys, candidate.name) !=
                   scene.reference_keys.end();
    });
    const bool has_screen = screen != screens.screens.end();
    const auto capture = std::ranges::find_if(scene.elements, [](const auto& element) {
        return is_local_capture(element.source_anchor.path);
    });
    const bool has_capture = capture != scene.elements.end();
    auto elements = Json::array();
    for (const auto& element : scene.elements)
        elements.push_back({{"id", element.id}, {"label", element.label}});
    lapilli::OrderedSet<std::string> program_ids;
    for (const auto& id : scene.active_domain_ids)
        if (const auto row = programs.find(id); row != programs.end())
            for (const auto& program : row->second->program_domains)
                program_ids.add(program.program_domain_id);
    auto sorted = program_ids.values();
    std::ranges::stable_sort(sorted, lapilli::text::JsLess{});
    const auto& label =
        scene.annotation && scene.annotation->label ? *scene.annotation->label : scene.label;
    return {{"id", scene.id},
            {"label", label},
            {"kind", scene.kind},
            {"stack", has_screen ? Json(kStacks.at(static_cast<std::size_t>(screen->stack)))
                                 : Json(nullptr)},
            {"fidelity", has_capture  ? "capture"
                         : has_screen ? "wireframe"
                                      : "tree"},
            {"captureUrl", has_capture ? Json(capture->source_anchor.path) : Json(nullptr)},
            {"wireframe", has_screen ? wireframe(*screen) : Json(nullptr)},
            {"elements", std::move(elements)},
            {"businessDomainIds", scene.active_domain_ids},
            {"programDomainIds", sorted},
            {"transitionSceneIds", scene.transition_scene_ids}};
}
} // namespace

Json build_scene_view(const knowledge::SceneInspection& inspection,
                      const screens::ScreenGraph& screens,
                      const knowledge::DomainCorrespondenceQuery& correspondence) {
    Programs programs;
    for (const auto& row : correspondence.business_domains)
        programs.insert_or_assign(row.business_domain_id, &row);
    auto scenes = Json::array();
    for (const auto& scene : inspection.scenes)
        if (!scene.tombstone) scenes.push_back(encode_scene(scene, screens, programs));
    return {{"scenes", std::move(scenes)}};
}

} // namespace anatomia::web_cache
