#include "project/cache.hpp"
#include "project/query_adapters.hpp"

namespace anatomia::mcp {
Result tool_projects_analyze(const ToolContext& source, const Json& args) {
    if (!source.manager) return Unexpected{Error{std::string{detail::kManagerRequired}}};
    const auto project = detail::project_id(args);
    if (!project) return Unexpected{project.error()};
    auto& manager = *source.manager;
    const auto id = manager.resolve_id(*project);
    if (!id) return Unexpected{Error{id.error().message}};
    const auto before = manager.cache().hits();
    const auto ctx = manager.analyze_project(*id);
    if (!ctx) return Unexpected{Error{ctx.error().message}};
    return Json{{"project", *id},
                {"files", (*ctx)->files.size()},
                {"functions", (*ctx)->functions.size()},
                {"cacheHit", manager.cache().hits() > before}};
}
} // namespace anatomia::mcp
