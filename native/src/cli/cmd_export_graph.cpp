// @spec export-graph
#include "cli/common_args.hpp"
#include "cli/node_files.hpp"
#include "core/analyze.hpp"
#include "web/export/export.hpp"

namespace anatomia::cli {
namespace {
Result export_graph(const CommonArgs& options, const core::AnalysisContext& context) {
    using Mode = web::ExportOptions::Mode;
    const auto html = web::export_graph_html(
        context, {.title = std::nullopt,
                  .mode = options.export_entrypoints ? Mode::Entrypoints : Mode::Graph});
    if (!html) return Unexpected{Error{std::string{web::to_string(html.error())}}};
    const auto path = options.output.value_or("graph.html");
    const auto written = write_text(path, *html);
    if (!written) return Unexpected{written.error()};
    const auto& unresolved = context.graph.raw().unresolved;
    return Output{"exported graph to " + path + " (" + std::to_string(context.files.size()) +
                  " files, " + std::to_string(context.functions.size()) + " functions, " +
                  std::to_string(unresolved ? unresolved->size() : 0) + " unresolved calls)"};
}
} // namespace

Result cmd_export_graph(Arguments args) {
    const auto options = parse_common("export-graph", args);
    if (!options) return Unexpected{options.error()};
    return crash_on_error(observed("export-graph", {}, options->repo, options->project, [&] {
        return with_context(*options, [&](const core::AnalysisContext& context) {
            return export_graph(*options, context);
        });
    }));
}
} // namespace anatomia::cli
