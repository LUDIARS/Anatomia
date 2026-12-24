#include "core/analyze.hpp"
#include "patterns/scan.hpp"

#include <lapilli/fs.hpp>

namespace anatomia::patterns {
namespace {
using detail::Names;
using detail::Ownership;
namespace scan = frameworks::scan;
ScanOptions fan_out(const core::AnalysisContext& ctx, const Ownership& owners) {
    lapilli::OrderedMap<std::string, std::vector<const FunctionNode*>> classes;
    for (const auto& fn : ctx.functions) {
        if (!fn.id || fn.id->value.empty() || !fn.enclosing_type || fn.enclosing_type->empty())
            continue;
        if (auto* items = classes.get(*fn.enclosing_type))
            items->push_back(&fn);
        else
            classes.set(*fn.enclosing_type, {&fn});
    }
    ScanOptions options;
    auto& data = options.class_fan_out.emplace();
    const auto& graph = ctx.graph.raw();
    for (const auto& [name, functions] : classes) {
        std::set<AnchorId> callees;
        Names from;
        Names to;
        const auto* location = &functions.front()->source_range;
        for (const auto* fn : functions) {
            if (location->start.line > fn->source_range.start.line) location = &fn->source_range;
            const auto* calls = graph.adjacency.get(*fn->id);
            if (calls)
                for (const auto& edge : *calls) {
                    if (edge.kind != EdgeKind::Calls || !graph.nodes.has(edge.to)) continue;
                    callees.insert(edge.to);
                    if (owners.contains(edge.to))
                        to.insert(owners.at(edge.to).begin(), owners.at(edge.to).end());
                }
            const auto* incoming = graph.reverse_adjacency.get(*fn->id);
            if (incoming)
                for (const auto& edge : *incoming) {
                    if (edge.kind != EdgeKind::Calls || !graph.nodes.has(edge.from) ||
                        !owners.contains(edge.from))
                        continue;
                    from.insert(owners.at(edge.from).begin(), owners.at(edge.from).end());
                }
        }
        data.set(name, {callees.size(),
                        to.size(),
                        {from.begin(), from.end()},
                        scan::relative(ctx.repo_path, location->file_path),
                        location->start.line});
    }
    return options;
}
} // namespace

Expected<std::vector<AccessPattern>, PatternError> detect_access_patterns(
    const core::AnalysisContext& ctx) {
    std::vector<ScanFile> files;
    for (const auto& file : ctx.files) {
        auto result = lapilli::fs::read_file(lapilli::fs::from_utf8(file.path),
                                             lapilli::json::JsonLimits{}.max_bytes);
        files.push_back({file.path, lapilli::text::sanitize_utf8(result.bytes)});
    }
    const std::vector<domains::DetectionResult> empty;
    const auto& domains = ctx.domains ? *ctx.domains : empty;
    return scan_for_patterns(files, ctx.functions, domains, ctx.repo_path,
                             fan_out(ctx, detail::ownership(domains)));
}
} // namespace anatomia::patterns
