#include "screens/detect.hpp"

#include "core/analyze.hpp"
#include "screens/scan.hpp"

#include <lapilli/fs.hpp>

#include <array>

namespace anatomia::screens {
namespace {
std::string stack_name(ScreenStack stack) {
    constexpr std::array<std::string_view, 3> kNames{"web", "unity", "native"};
    return std::string(kNames.at(static_cast<std::size_t>(stack)));
}
std::string kind_name(ScreenKind kind) {
    constexpr std::array<std::string_view, 7> kNames{"page", "view", "panel", "dialog",
                                                     "menu", "hud",  "scene"};
    return std::string(kNames.at(static_cast<std::size_t>(kind)));
}
void summarize(ScreenGraph& graph) {
    std::stable_sort(graph.screens.begin(), graph.screens.end(), [](const auto& a, const auto& b) {
        const auto stack = detail::scan::compare(stack_name(a.stack), stack_name(b.stack));
        if (stack != 0) return stack < 0;
        const auto kind = detail::scan::compare(kind_name(a.kind), kind_name(b.kind));
        if (kind != 0) return kind < 0;
        return detail::scan::compare(a.name, b.name) < 0;
    });
    auto& counts = graph.summary;
    counts.total = graph.screens.size();
    for (const auto& node : graph.screens) {
        const auto stack = stack_name(node.stack);
        const auto kind = kind_name(node.kind);
        counts.by_stack.set(stack, counts.by_stack.get_copy(stack).value_or(0) + 1);
        counts.by_kind.set(kind, counts.by_kind.get_copy(kind).value_or(0) + 1);
        counts.edges += node.contains.size() + node.navigates_to.size();
    }
}
} // namespace

std::string_view to_string(ScreenError error) noexcept {
    return error == ScreenError::Source ? "source" : "pattern";
}
Expected<ScreenGraph, ScreenError> scan_for_screens(
    std::span<const ScanFile> files, std::span<const FunctionNode> functions,
    std::span<const domains::DetectionResult> results, std::string_view repo_path) {
    std::map<AnchorId, detail::Names> owners;
    for (const auto& d : results) {
        if (d.role == domains::DomainRole::Policy) continue;
        for (const auto& anchor : d.implementors) owners[anchor].insert(d.domain);
    }
    std::map<std::string, detail::Names> by_file;
    for (const auto& fn : functions) {
        if (!fn.id || fn.id->value.empty() || !owners.contains(*fn.id)) continue;
        const auto& names = owners.at(*fn.id);
        by_file[fn.source_range.file_path].insert(names.begin(), names.end());
    }
    detail::Inventory inv;
    for (const auto& file : files)
        detail::inspect(inv, file, detail::scan::relative(repo_path, file.path));
    detail::compose(inv, files);
    if (inv.matcher.error) return Unexpected{ScreenError::Pattern};
    ScreenGraph graph;
    std::set<std::pair<std::string, std::string>> seen;
    for (auto& [file, node] : inv.declarations) {
        if (!seen.emplace(node.name, node.file).second) continue;
        inv.scenes.erase(node.name);
        const auto& names = by_file[file];
        node.domains.assign(names.begin(), names.end());
        graph.screens.push_back(std::move(node));
    }
    for (const auto& name : inv.scenes)
        graph.screens.push_back({name,
                                 "",
                                 0,
                                 ScreenKind::Scene,
                                 ScreenStack::Unity,
                                 name,
                                 {},
                                 {},
                                 {},
                                 "scene referenced via LoadScene",
                                 {}});
    summarize(graph);
    return graph;
}

Expected<ScreenGraph, ScreenError> detect_screens(const core::AnalysisContext& ctx) {
    std::vector<ScanFile> files;
    for (const auto& file : ctx.files) {
        const auto result = lapilli::fs::read_file(lapilli::fs::from_utf8(file.path),
                                                   lapilli::json::JsonLimits{}.max_bytes);
        files.push_back({file.path, lapilli::text::sanitize_utf8(result.bytes)});
    }
    const std::vector<domains::DetectionResult> empty;
    return scan_for_screens(files, ctx.functions, ctx.domains ? *ctx.domains : empty,
                            ctx.repo_path);
}
} // namespace anatomia::screens
