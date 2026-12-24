// Domain: delivery-surface
#include "web/export/entrypoint_vis.hpp"
#include "web/export/export.hpp"
#include "web/export/vis_data.hpp"

#include <lapilli/test/check.hpp>

#include <type_traits>
#include <utility>

namespace anatomia::web {

static_assert(std::is_same_v<decltype(group_palette), const std::vector<std::string>>);
static_assert(std::is_same_v<decltype(edge_colors), const ColorMap>);
static_assert(
    std::is_same_v<decltype(export_graph_html(std::declval<const core::AnalysisContext&>())),
                   Expected<std::string, ExportError>>);
static_assert(std::is_same_v<decltype(build_vis_data(std::declval<const core::AnalysisContext&>())),
                             Expected<VisData, ExportError>>);
static_assert(std::is_same_v<decltype(build_entry_point_vis_data(
                                 std::declval<const entrypoints::EntryPointGraph&>(), "")),
                             VisData>);

constexpr auto kGraphProjection =
    "the class projection and dashed frontier stay distinct from the function view";
LAPILLI_TEST(kGraphProjection) {
    VisData data{};
    data.nodes.emplace_back().id = "fn";
    data.views.class_view.nodes.emplace_back().id = "owner";
    data.edges.emplace_back().dashes = true;
    LAPILLI_CHECK(!data.views.function);
    LAPILLI_CHECK_EQ(data.nodes.front().id, "fn");
    LAPILLI_CHECK_EQ(data.views.class_view.nodes.front().id, "owner");
    LAPILLI_CHECK_EQ(data.edges.front().dashes, true);
    LAPILLI_CHECK(!data.edges.front().member_edge_count);
    LAPILLI_CHECK(data.views.class_view.edges.empty());
}

} // namespace anatomia::web
