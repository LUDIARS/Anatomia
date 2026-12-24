// Domain: delivery-surface
#pragma once

#include "common/expected.hpp"
#include "common/types.hpp"

#include <lapilli/ordered.hpp>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::core {
struct AnalysisContext;
} // namespace anatomia::core
namespace anatomia::project {
enum class GraphViewMode;
} // namespace anatomia::project

namespace anatomia::web {

enum class ExportError : std::uint8_t { Graph, Taxonomy, EntryPoints, Serialization };
// Return a stable diagnostic label for a graph export failure.
[[nodiscard]] std::string_view to_string(ExportError error) noexcept;

using ColorMap = lapilli::OrderedMap<std::string, std::string>;
extern const std::vector<std::string> group_palette;
extern const ColorMap edge_colors;

// Details used by graph inspection, including class and lifecycle evidence.
struct VisNodeMeta {
    std::string name;
    std::string kind;
    std::string file;
    std::size_t line = 0;
    std::string domain;
    double coupling = 0;
    double cyclomatic = 0;
    std::size_t fan_in = 0;
    std::size_t fan_out = 0;
    std::size_t domain_overlap = 0;
    std::size_t cross_domain_depth = 0;
    std::vector<std::string> member_anchors;
    std::size_t member_count = 0;
    std::optional<std::string> lifecycle;
    std::optional<std::string> lifecycle_phase;
    std::vector<std::string> lifecycle_events;
};

// A vis-network node with its display style and inspection metadata.
struct VisNode {
    struct Color {
        struct Highlight {
            std::string background;
            std::string border;
        };
        std::string background;
        std::string border;
        Highlight highlight;
    };
    struct Font {
        std::string color;
        double size;
    };

    std::string id;
    std::string label;
    std::string title;
    std::string group;
    Color color;
    double size;
    Font font;
    VisNodeMeta meta; // Serialized as "_meta".
};

// A styled directed edge with an optional count of collapsed member edges.
struct VisEdge {
    struct Font {
        double size;
        std::string color;
        double stroke_width;
    };
    struct Color {
        std::string color;
        double opacity;
    };

    std::string from;
    std::string to;
    std::string label;
    std::string arrows;
    Font font;
    Color color;
    double width;
    std::optional<bool> dashes;
    std::optional<std::size_t> member_edge_count;
};

// Counts and selected view mode displayed for a graph projection.
struct VisSummary {
    std::string title;
    std::size_t file_count = 0;
    std::size_t func_count = 0;
    std::size_t node_count = 0;
    std::size_t edge_count = 0;
    std::size_t group_count = 0;
    std::size_t unresolved_count = 0;
    std::optional<project::GraphViewMode> view_mode;
};

// Nodes, edges, legend and summary for one display projection.
struct VisGraphView {
    struct LegendEntry {
        std::string group;
        std::string color;
    };

    std::vector<VisNode> nodes;
    std::vector<VisEdge> edges;
    std::vector<std::string> groups;
    ColorMap group_colors;
    std::vector<LegendEntry> legend;
    VisSummary summary;
};

// Default projection, alternate views and unresolved calls for the viewer.
struct VisData : VisGraphView {
    struct Views {
        VisGraphView class_view; // JSON key "class". The top level is the default function view.
        std::optional<VisGraphView> function;
    };

    std::vector<UnresolvedCall> unresolved;
    project::GraphViewMode default_view{};
    Views views;
};

// Optional module lookup for grouping functions in the exported graph.
struct VisBuildOptions {
    std::function<std::optional<std::string>(std::string_view, std::string_view)> module_resolver;
};

// Assign palette entries to distinct group names in JS sort order.
[[nodiscard]] ColorMap build_group_color_map(std::span<const std::string> groups);
// Derive the group from the relative directory or top-level file name.
[[nodiscard]] std::string group_for(std::string_view file_path, std::string_view repo_path);
// Scale complexity to the viewer's bounded node size.
[[nodiscard]] double size_for_cyclomatic(double cyclomatic);
// Build the function and class projections without changing the analysis graph.
[[nodiscard]] Expected<VisData, ExportError> build_vis_data(
    const core::AnalysisContext& ctx, std::optional<std::string_view> title = std::nullopt,
    const VisBuildOptions& opts = VisBuildOptions{});

} // namespace anatomia::web
