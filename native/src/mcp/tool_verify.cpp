// @spec verify — 5 ゲート検証パイプライン
#include "common/json_records.hpp"
#include "core/verdict.hpp"
#include "project/query_adapters.hpp"
#include "supply/verify_session.hpp"

namespace anatomia::mcp {
Result tool_verify(const ToolContext& source, const Json& args) {
    const auto diff = detail::text(args, "diff");
    if (!diff) return Unexpected{diff.error()};
    return detail::with_analysis(source, args, [&](const core::AnalysisContext& ctx) -> Result {
        const auto session = supply::shared_verify_session();
        if (!session) return Unexpected{Error{session.error().message}};
        core::VerifyOptions options;
        options.providers = &(*session)->providers;
        options.card_cache = (*session)->card_cache.get();
        const auto verdict = core::build_verdict(ctx, *diff, std::nullopt, options);
        if (!verdict) return Unexpected{Error{verdict.error().message}};
        return records::encode(*verdict);
    });
}
} // namespace anatomia::mcp
