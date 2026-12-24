// Domain: delivery-surface
#pragma once

#include "common/expected.hpp"
#include "web/export/vis_data.hpp"

#include <optional>
#include <string>

namespace anatomia::core {
struct AnalysisContext;
} // namespace anatomia::core

namespace anatomia::web {

// Optional settings for a standalone graph document.
struct ExportOptions {
    enum class Mode { Graph, Entrypoints };
    std::optional<std::string> title;
    std::optional<Mode> mode;
};

// Render the complete standalone HTML document in Node output order.
[[nodiscard]] Expected<std::string, ExportError> export_graph_html(
    const core::AnalysisContext& ctx, const ExportOptions& opts = ExportOptions{});

} // namespace anatomia::web
