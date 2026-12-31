#include "screens/json.hpp"

#include <array>

namespace anatomia::screens {
namespace {
constexpr std::array<std::string_view, 3> kStacks{"web", "unity", "native"};
constexpr std::array<std::string_view, 7> kKinds{"page", "view", "panel", "dialog",
                                                 "menu", "hud",  "scene"};

Json screen_json(const ScreenNode& screen) {
    Json out = {{"name", screen.name},
                {"file", screen.file},
                {"line", screen.line},
                {"kind", kind_name(screen.kind)},
                {"stack", stack_name(screen.stack)}};
    if (screen.route) out["route"] = *screen.route;
    out["contains"] = screen.contains;
    if (screen.contains_qualified) out["containsQualified"] = *screen.contains_qualified;
    out["navigatesTo"] = screen.navigates_to;
    out["reason"] = screen.reason;
    out["domains"] = screen.domains;
    return out;
}

Json counts_json(const lapilli::OrderedMap<std::string, std::size_t>& counts) {
    auto out = Json::object();
    for (const auto& [name, count] : counts) out[name] = count;
    return out;
}
} // namespace

std::string_view stack_name(ScreenStack stack) {
    return kStacks.at(static_cast<std::size_t>(stack));
}
std::string_view kind_name(ScreenKind kind) { return kKinds.at(static_cast<std::size_t>(kind)); }

Json graph_json(const ScreenGraph& graph) {
    auto screens = Json::array();
    for (const auto& screen : graph.screens) screens.push_back(screen_json(screen));
    const auto& summary = graph.summary;
    return {{"screens", std::move(screens)},
            {"summary",
             {{"total", summary.total},
              {"byStack", counts_json(summary.by_stack)},
              {"byKind", counts_json(summary.by_kind)},
              {"edges", summary.edges}}}};
}

} // namespace anatomia::screens
