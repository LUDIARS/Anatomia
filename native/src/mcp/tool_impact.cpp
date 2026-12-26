#include "project/query_adapters.hpp"

namespace anatomia::mcp {
Result tool_impact(const ToolContext& source, const Json& args) {
    const auto anchor = detail::text(args, "anchor");
    if (!anchor) return Unexpected{anchor.error()};
    return detail::with_analysis(source, args, [&](const core::AnalysisContext& ctx) -> Result {
        auto anchors = Json::array();
        for (auto& id : core::get_impact_radius(ctx, AnchorId{std::string{*anchor}}))
            anchors.push_back(std::move(id.value));
        return Json{{"anchors", std::move(anchors)}};
    });
}
} // namespace anatomia::mcp
