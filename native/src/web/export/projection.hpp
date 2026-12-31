#pragma once

#include "supply/metrics.hpp"
#include "web/export/vis_data.hpp"

namespace anatomia::web::detail {
// Use the original analysis graph and its measurements, without re-running analysis.
[[nodiscard]] VisData project_views(const core::AnalysisContext& ctx,
                                    std::span<const supply::NodeMetrics> metrics,
                                    std::optional<std::string_view> title,
                                    const VisBuildOptions& options);
} // namespace anatomia::web::detail
