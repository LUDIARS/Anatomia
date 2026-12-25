#include "project/query_adapters.hpp"

namespace anatomia::mcp {
Result tool_projects_list(const ToolContext& source, const Json&) {
    if (!source.manager) return Unexpected{Error{std::string{detail::kManagerRequired}}};
    return project::detail::list_json(*source.manager);
}
} // namespace anatomia::mcp
