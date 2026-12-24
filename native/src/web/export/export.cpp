#include "web/export/export.hpp"

#include "common/js/node_path.hpp"
#include "core/analyze.hpp"
#include "domains/retune/load_taxonomy.hpp"
#include "entrypoints/coloring.hpp"
#include "entrypoints/derive.hpp"
#include "entrypoints/detect.hpp"
#include "web/export/document.hpp"
#include "web/export/entrypoint_vis.hpp"

namespace anatomia::web {
namespace {
Expected<VisData, ExportError> export_view(const core::AnalysisContext& ctx,
                                           const ExportOptions& options) {
    if (options.mode != ExportOptions::Mode::Entrypoints) {
        VisBuildOptions config;
        if (auto resolver = domains::retune::load_taxonomy_resolver(ctx.repo_path))
            config.module_resolver = std::move(*resolver);
        return build_vis_data(ctx, options.title, config);
    }
    const auto manifest = entrypoints::detect_entry_points(ctx);
    if (!manifest) return Unexpected{ExportError::EntryPoints};
    const auto coloring = entrypoints::build_coloring(ctx);
    const auto graph =
        entrypoints::derive_entry_point_graph({"local", "local", ctx, *manifest, &coloring});
    if (!graph) return Unexpected{ExportError::EntryPoints};
#ifdef _WIN32
    namespace path = node_path::win32;
#else
    namespace path = node_path::posix;
#endif
    return build_entry_point_vis_data(*graph,
                                      options.title.value_or(path::basename(ctx.repo_path)));
}
} // namespace
Expected<std::string, ExportError> export_graph_html(const core::AnalysisContext& ctx,
                                                     const ExportOptions& opts) {
    auto view = export_view(ctx, opts);
    if (!view) return Unexpected{view.error()};
    try {
        return detail::render_document(view->summary.title, detail::graph_payload(*view));
    } catch (const Json::exception&) {
        return Unexpected{ExportError::Serialization};
    }
}
} // namespace anatomia::web
