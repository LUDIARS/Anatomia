// @spec feature: context 供給（ContextBundle / landing / impact）
#include "common/json_records.hpp"
#include "core/bundle.hpp"
#include "project/query_adapters.hpp"

namespace anatomia::mcp {
Result tool_context(const ToolContext& source, const Json& args) {
    const auto task = detail::text(args, "task");
    if (!task) return Unexpected{task.error()};
    return detail::with_analysis(source, args, [&](const core::AnalysisContext& ctx) -> Result {
        core::BundleRequest request;
        request.task = *task;
        const auto bundle = core::build_context_bundle(ctx, request);
        if (!bundle) return Unexpected{Error{bundle.error().message}};
        return records::encode(*bundle);
    });
}
} // namespace anatomia::mcp
