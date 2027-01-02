#include "web/source_view_content.hpp"

#include "core/analyze.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <utility>

namespace anatomia::web {
namespace {
constexpr std::size_t kLinesBefore = 40;
constexpr std::size_t kLinesAfter = 80;
constexpr std::size_t kPartnerLimit = 30;
constexpr std::string_view kByteOrderMark = "\xEF\xBB\xBF";

const FunctionNode* enclosing_function(const core::AnalysisContext& ctx, std::string_view file,
                                       std::size_t line) {
    const auto span = [](const FunctionNode& fn) {
        return fn.source_range.end.line - fn.source_range.start.line;
    };
    const FunctionNode* best = nullptr;
    for (const auto& fn : ctx.functions) {
        const auto& range = fn.source_range;
        if (!fn.id || line < range.start.line + 1 || line > range.end.line + 1) continue;
        if (source_relative(ctx.repo_path, range.file_path) != file) continue;
        if (!best || span(fn) < span(*best)) best = &fn;
    }
    return best;
}

std::vector<SourcePartner> partners(const core::AnalysisContext& ctx, const AnchorId& id,
                                    const std::vector<CodeNode>& nodes) {
    std::vector<SourcePartner> result;
    for (const auto& node : nodes) {
        if (node.id == id) continue;
        result.push_back({node.id, node.name,
                          source_relative(ctx.repo_path, node.source_range.file_path),
                          node.source_range.start.line + 1});
    }
    std::ranges::stable_sort(result, [](const SourcePartner& a, const SourcePartner& b) {
        const int order = lapilli::text::js_compare(a.file, b.file);
        return order ? order < 0 : a.line < b.line;
    });
    return result;
}

EnclosingSource describe(const core::AnalysisContext& ctx, const FunctionNode& fn) {
    const auto& id = fn.id.value();
    EnclosingSource result{
        .anchor = id,
        .name = fn.name,
        .enclosing_type = fn.enclosing_type,
        .start_line = fn.source_range.start.line + 1,
        .end_line = fn.source_range.end.line + 1,
        .callers = partners(ctx, id, ctx.graph.predecessors(id, EdgeKind::Calls)),
        .callees = partners(ctx, id, ctx.graph.neighbors(id, EdgeKind::Calls))};
    for (auto* list : {&result.callers, &result.callees}) {
        if (list->size() <= kPartnerLimit) continue;
        list->resize(kPartnerLimit);
        result.truncated = true;
    }
    return result;
}
} // namespace

std::vector<std::string> split_source_lines(std::string_view text) {
    std::vector<std::string> lines;
    for (;;) {
        const auto end = text.find_first_of("\r\n");
        lines.emplace_back(text.substr(0, end));
        if (end == std::string_view::npos) break;
        text.remove_prefix(end + (text.substr(end).starts_with("\r\n") ? 2 : 1));
    }
    if (lines.size() > 1 && lines.back().empty()) lines.pop_back();
    return lines;
}

SourceViewResult<SourceViewContent> build_source_view_content(const core::AnalysisContext& ctx,
                                                              const SourceTarget& target) {
    const auto bytes = lapilli::fs::read_file_or_throw(lapilli::fs::from_utf8(target.absolute_path),
                                                       kSourceViewMaxBytes);
    if (!lapilli::text::is_valid_utf8(bytes)) {
        return Unexpected(
            SourceViewFailure{"not-utf8", "UTF-8 として読めないファイルのため表示できません。"});
    }
    // TextDecoder removes one byte order mark and the TypeScript replace removes a second.
    std::string_view text = bytes;
    for (int i = 0; i < 2 && text.starts_with(kByteOrderMark); ++i)
        text.remove_prefix(kByteOrderMark.size());
    auto all = split_source_lines(text);
    SourceViewContent content;
    content.start = target.line > kLinesBefore ? target.line - kLinesBefore : 1;
    const auto end = std::min(all.size(), target.line + kLinesAfter);
    for (auto i = content.start; i <= end; ++i) content.lines.push_back(std::move(all.at(i - 1)));
    if (const auto* fn = enclosing_function(ctx, target.file, target.line))
        content.enclosing = describe(ctx, *fn);
    return content;
}

} // namespace anatomia::web
