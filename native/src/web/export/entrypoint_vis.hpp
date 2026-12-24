// Domain: delivery-surface
#pragma once

#include "entrypoints/types.hpp"
#include "web/export/vis_data.hpp"

#include <string_view>

namespace anatomia::web {

// Shape the entry reachability graph for the interactive viewer.
[[nodiscard]] VisData build_entry_point_vis_data(const entrypoints::EntryPointGraph& graph,
                                                 std::string_view title);

} // namespace anatomia::web
