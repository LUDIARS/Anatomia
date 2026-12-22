#include "registry.hpp"

#include <algorithm>
#include <array>

namespace anatomia::mcp {
namespace {
constexpr std::array kTools{
    Tool{"anatomia.map.domains", false, tool_map_domains},
    Tool{"anatomia.map.functions", false, tool_map_functions},
    Tool{"anatomia.map.function", false, tool_map_function},
    Tool{"anatomia.context", false, tool_context},
    Tool{"anatomia.verify", false, tool_verify},
    Tool{"anatomia.where", false, tool_where},
    Tool{"anatomia.find", false, tool_find},
    Tool{"anatomia.callers", false, tool_callers},
    Tool{"anatomia.callees", false, tool_callees},
    Tool{"anatomia.impact", false, tool_impact},
    Tool{"anatomia.domains.suggest", false, tool_domains_suggest},
    Tool{"anatomia.scenes", true, tool_scenes},
    Tool{"anatomia.knowledge.status", true, tool_knowledge_status},
    Tool{"anatomia.knowledge.migration.plan", true, tool_knowledge_migration_plan},
    Tool{"anatomia.projects.list", true, tool_projects_list},
    Tool{"anatomia.projects.add", true, tool_projects_add},
    Tool{"anatomia.projects.analyze", true, tool_projects_analyze},
};
} // namespace

std::span<const Tool> tools() { return kTools; }

const Tool* find_tool(std::string_view name) {
    const auto found = std::ranges::find(kTools, name, &Tool::name);
    return found == kTools.end() ? nullptr : &*found;
}

} // namespace anatomia::mcp
