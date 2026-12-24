// Domain: dynamic-analysis
#pragma once

#include "common/types.hpp"

#include <cstddef>
#include <span>
#include <string>
#include <vector>

namespace anatomia::dynamic {

// Graph anchors split into lit and dim sets for the active frame.
struct ActiveOverlay {
    std::vector<std::string> lit_anchors;
    std::vector<std::string> dim_anchors;
    std::size_t lit_count = 0;
    std::size_t total_count = 0;
};

// Project raw zone activity onto the supplied graph nodes.
[[nodiscard]] ActiveOverlay build_active_overlay(std::span<const std::string> active_zone_set,
                                                 std::span<const CodeNode> graph_nodes);

} // namespace anatomia::dynamic
