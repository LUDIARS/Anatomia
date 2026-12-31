#include "web/source_view_candidates.hpp"

#include "core/analyze.hpp"

#include <lapilli/ordered.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <utility>

namespace anatomia::web {
namespace {
bool by_location(const SourceViewCandidate& a, const SourceViewCandidate& b) {
    if (const int order = lapilli::text::js_compare(a.file, b.file)) return order < 0;
    if (a.line != b.line) return a.line < b.line;
    return lapilli::text::js_compare(a.name, b.name) < 0;
}
} // namespace

SourceViewResult<std::vector<SourceViewCandidate>> source_view_candidates(
    const core::AnalysisContext& ctx, std::string_view domain) {
    const core::DetectionResult* detection = nullptr;
    if (ctx.domains) {
        const auto found = std::ranges::find(*ctx.domains, domain, &core::DetectionResult::domain);
        if (found != ctx.domains->end()) detection = &*found;
    }
    if (!detection) {
        return Unexpected(SourceViewFailure{
            "unknown-domain", "ドメイン \"" + std::string(domain) + "\" は解析結果にありません。"});
    }
    lapilli::OrderedMap<std::string, const FunctionNode*> functions;
    for (const auto& fn : ctx.functions)
        if (fn.id && !fn.id->value.empty()) functions.set(fn.id->value, &fn);
    lapilli::OrderedSet<std::string> seen;
    std::vector<SourceViewCandidate> candidates;
    for (const auto& anchor : detection->implementors) {
        if (seen.has(anchor.value)) continue;
        seen.add(anchor.value);
        const auto* entry = functions.get(anchor.value);
        if (!entry) continue;
        const auto& fn = **entry;
        candidates.push_back({anchor, fn.name, fn.enclosing_type,
                              source_relative(ctx.repo_path, fn.source_range.file_path),
                              fn.source_range.start.line + 1});
    }
    std::ranges::stable_sort(candidates, by_location);
    return candidates;
}

std::optional<std::string> analyzed_content_hash(const core::AnalysisContext& ctx,
                                                 std::string_view file) {
    const auto found = std::ranges::find_if(ctx.files, [&](const FileNode& entry) {
        return source_relative(ctx.repo_path, entry.path) == file;
    });
    return found == ctx.files.end() ? std::nullopt : found->content_hash;
}

} // namespace anatomia::web
