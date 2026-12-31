#include "web/export/vis_data.hpp"

#include <lapilli/js_math.hpp>
#include <lapilli/text.hpp>

#include <set>

namespace anatomia::web {
const std::vector<std::string> group_palette = {
    "#58a6ff", "#3fb950", "#d29922", "#f78166", "#bc8cff", "#39c5cf", "#e3b341", "#ff7b72",
    "#7ee787", "#ffa657", "#79c0ff", "#56d364", "#e3b341", "#ffa28b", "#d2a8ff"};
const ColorMap edge_colors = {{"calls", "#58a6ff"},      {"reads", "#3fb950"},
                              {"writes", "#d29922"},     {"depends", "#bc8cff"},
                              {"implements", "#39c5cf"}, {"overrides", "#ffa657"},
                              {"includes", "#f78166"}};
ColorMap build_group_color_map(std::span<const std::string> groups) {
    const std::set<std::string, lapilli::text::JsLess> sorted(groups.begin(), groups.end());
    ColorMap result;
    for (const auto& group : sorted)
        result.set(group, group_palette.at(result.size() % group_palette.size()));
    return result;
}
double size_for_cyclomatic(double cyclomatic) {
    return lapilli::js_math::js_max(8, lapilli::js_math::js_min(32, 8 + cyclomatic * 2));
}
std::string_view to_string(ExportError error) noexcept {
    switch (error) {
        case ExportError::Graph: return "graph";
        case ExportError::Taxonomy: return "taxonomy";
        case ExportError::EntryPoints: return "entrypoints";
        case ExportError::Serialization: return "serialization";
    }
    return "export";
}
} // namespace anatomia::web
