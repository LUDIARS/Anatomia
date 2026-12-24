#include "core/analyze.hpp"
#include "web/export/projection.hpp"
#include "web/export/vis_data.hpp"

namespace anatomia::web {
Expected<VisData, ExportError> build_vis_data(const core::AnalysisContext& ctx,
                                              std::optional<std::string_view> title,
                                              const VisBuildOptions& options) {
    supply::DomainMembership membership;
    if (ctx.domains) {
        for (const auto& d : *ctx.domains) membership.set(d.domain, d.implementors);
    }
    const auto metrics = supply::compute_metrics(ctx.graph, membership);
    if (!metrics) return Unexpected{ExportError::Graph};
    return detail::project_views(ctx, *metrics, title, options);
}
} // namespace anatomia::web
