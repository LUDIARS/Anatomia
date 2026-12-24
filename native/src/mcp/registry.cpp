// Domain: delivery-surface
#include "registry.hpp"

#include <algorithm>
#include <array>

namespace anatomia::mcp {
namespace {
constexpr std::array kTools{
    ToolView{"anatomia.map.domains", false, tool_map_domains},
    ToolView{"anatomia.map.functions", false, tool_map_functions},
    ToolView{"anatomia.map.function", false, tool_map_function},
    ToolView{"anatomia.context", false, tool_context},
    ToolView{"anatomia.verify", false, tool_verify},
    ToolView{"anatomia.where", false, tool_where},
    ToolView{"anatomia.find", false, tool_find},
    ToolView{"anatomia.callers", false, tool_callers},
    ToolView{"anatomia.callees", false, tool_callees},
    ToolView{"anatomia.impact", false, tool_impact},
    ToolView{"anatomia.domains.suggest", false, tool_domains_suggest},
    ToolView{"anatomia.scenes", true, tool_scenes},
    ToolView{"anatomia.knowledge.status", true, tool_knowledge_status},
    ToolView{"anatomia.knowledge.migration.plan", true, tool_knowledge_migration_plan},
    ToolView{"anatomia.projects.list", true, tool_projects_list},
    ToolView{"anatomia.projects.add", true, tool_projects_add},
    ToolView{"anatomia.projects.analyze", true, tool_projects_analyze},
};
} // namespace

std::span<const ToolView> tools() { return kTools; }

const ToolView* find_tool(std::string_view name) {
    const auto found = std::ranges::find(kTools, name, &ToolView::name);
    return found == kTools.end() ? nullptr : &*found;
}

} // namespace anatomia::mcp
