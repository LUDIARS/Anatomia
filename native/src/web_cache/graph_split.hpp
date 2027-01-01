#pragma once

#include "project/profile.hpp"
#include "web/export/vis_data.hpp"
#include "web_cache/types.hpp"

#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace anatomia::web_cache {

// The strongest aggregated edges that the overview keeps, in total and per group.
inline constexpr std::size_t kOverviewEdgeCap = 12000;
inline constexpr std::size_t kOverviewEdgesPerGroup = 10;
// The real nodes and the displayed edges that one lazily fetched slice keeps.
inline constexpr std::size_t kSliceNodeCap = 4000;
inline constexpr std::size_t kSliceEdgeCap = 20000;

// Stable file-safe key of a group name.
[[nodiscard]] std::string slice_key(std::string_view group);
// The id of the pseudo node that stands for a neighbour group inside a slice.
[[nodiscard]] std::string boundary_node_id(std::string_view key);

// One prepared group. Its nodes and its inner edges borrow the VisData that it was built from.
struct GraphSlice {
    // An aggregated edge between a node and the pseudo node of a neighbour group.
    struct BoundaryEdge {
        std::string node;
        std::string neighbour;
        bool outgoing = false;
        std::size_t count = 0;
    };
    using Edge = std::variant<const web::VisEdge*, BoundaryEdge>;
    // A neighbour group that a kept edge still reaches, with the edges behind it.
    struct Neighbour {
        std::string group;
        std::string color;
        std::size_t count = 0;
    };
    std::string key;
    std::string name;
    project::GraphViewMode mode = project::GraphViewMode::Function;
    std::vector<const web::VisNode*> nodes;
    std::vector<Edge> edges;
    std::vector<Neighbour> boundary;
    std::size_t total_node_count = 0;
    std::size_t total_edge_count = 0;
    std::size_t pruned_node_count = 0;
    std::size_t pruned_edge_count = 0;
};
// The wire form of a slice.
[[nodiscard]] Json encode(const GraphSlice& slice);

// "function" or "class", the names of the slice directories.
[[nodiscard]] std::string_view mode_name(project::GraphViewMode mode) noexcept;

// Every slice by view mode, the function view first.
using GraphSlices = std::array<std::vector<GraphSlice>, 2>;

// One node per group, with the edges between groups reduced to the strongest connections.
[[nodiscard]] Json build_graph_overview(const web::VisData& data);
// Every group of either view has a slice in both modes, so a zoom never misses a file.
[[nodiscard]] GraphSlices build_graph_slices(const web::VisData& data [[clang::lifetimebound]]);

} // namespace anatomia::web_cache
