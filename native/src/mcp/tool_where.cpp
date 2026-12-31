// @spec 着地点のみ（where）
#include "project/query_adapters.hpp"
#include "supply/detectors.hpp"
#include "supply/json.hpp"

namespace anatomia::mcp {
Result tool_where(const ToolContext& source, const Json& args) {
    const auto task = detail::text(args, "task");
    if (!task) return Unexpected{task.error()};
    return detail::with_analysis(source, args, [&](const core::AnalysisContext& ctx) -> Result {
        const auto landings = supply::landings_for_task(
            ctx, {.description = std::string{*task}, .domain_hints = std::nullopt});
        if (!landings) return Unexpected{Error{landings.error().message}};
        return supply::encode_landings(*landings);
    });
}
} // namespace anatomia::mcp
