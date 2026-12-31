// @spec 画面構成検出
#include "cli/common_args.hpp"
#include "cli/node_files.hpp"
#include "frameworks/scan_text.hpp"
#include "screens/detect.hpp"
#include "screens/json.hpp"

#include <lapilli/text.hpp>

#include <algorithm>
#include <utility>
#include <vector>

namespace anatomia::cli {
namespace {
using Counts = lapilli::OrderedMap<std::string, std::size_t>;

std::string counts_text(const Counts& counts) {
    std::vector<std::pair<std::string, std::size_t>> rows(counts.begin(), counts.end());
    std::ranges::stable_sort(rows, [](const auto& left, const auto& right) {
        return frameworks::scan::compare(left.first, right.first) < 0;
    });
    std::string text;
    for (const auto& [name, count] : rows) {
        if (!text.empty()) text += ' ';
        text += name + ":" + std::to_string(count);
    }
    return text.empty() ? "-" : text;
}

void append_list(std::string& text, std::string_view label, const std::vector<std::string>& names) {
    if (!names.empty()) text.append(label).append(lapilli::text::js_join(names, ", "));
}

std::string screens_text(const screens::ScreenGraph& graph) {
    const auto& summary = graph.summary;
    auto text = "画面構成: " + std::to_string(summary.total) + " screens, " +
                std::to_string(summary.edges) +
                " edges\n  stacks: " + counts_text(summary.by_stack) +
                "\n  kinds:  " + counts_text(summary.by_kind) + "\n";
    for (const auto& screen : graph.screens) {
        text += "\n- " + screen.name + " [" + std::string{screens::stack_name(screen.stack)} + "/" +
                std::string{screens::kind_name(screen.kind)} + "]";
        if (screen.route && !screen.route->empty()) text += " " + *screen.route;
        if (!screen.file.empty())
            text += " (" + screen.file + ":" + std::to_string(screen.line) + ")";
        append_list(text, "\n    contains: ", screen.contains);
        append_list(text, "\n    → ", screen.navigates_to);
        append_list(text, "\n    domains: ", screen.domains);
    }
    return text;
}
} // namespace

Result cmd_screens(Arguments args) {
    const auto options = parse_common("screens", args);
    if (!options) return Unexpected{options.error()};
    return crash_on_error(observed("screens", {}, options->repo, options->project, [&] {
        return with_context(*options, [&](const core::AnalysisContext& context) -> Result {
            const auto graph = screens::detect_screens(context);
            if (!graph) return Unexpected{Error{std::string{screens::to_string(graph.error())}}};
            if (options->json) return json_output(screens::graph_json(*graph));
            return Output{screens_text(*graph)};
        });
    }));
}
} // namespace anatomia::cli
