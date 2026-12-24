// Domain: delivery-surface
#pragma once

#include "common/expected.hpp"

#include <lapilli/json.hpp>

#include <span>
#include <string>
#include <string_view>

namespace anatomia::core {
struct AnalysisContext;
} // namespace anatomia::core
namespace anatomia::project {
class ProjectManager;
} // namespace anatomia::project

namespace anatomia::mcp {

// Non-owning references to the server's single-project or managed context.
struct ToolContext {
    core::AnalysisContext* analysis = nullptr;
    project::ProjectManager* manager = nullptr;
};

// Handlers return diagnostics to the entry point for stderr reporting.
struct Error {
    std::string message;
    int exit_code = 2;
};

using Result = Expected<lapilli::Json, Error>;

// The registry and the string literals backing each name live for the entire process.
struct ToolView {
    std::string_view name;
    bool requires_manager;
    Result (*invoke)(const ToolContext&, const lapilli::Json&);
};

[[nodiscard]] std::span<const ToolView> tools();
[[nodiscard]] const ToolView* find_tool(std::string_view name);

[[nodiscard]] Result tool_map_domains(const ToolContext&, const lapilli::Json&);
[[nodiscard]] Result tool_map_functions(const ToolContext&, const lapilli::Json&);
[[nodiscard]] Result tool_map_function(const ToolContext&, const lapilli::Json&);
[[nodiscard]] Result tool_context(const ToolContext&, const lapilli::Json&);
[[nodiscard]] Result tool_verify(const ToolContext&, const lapilli::Json&);
[[nodiscard]] Result tool_where(const ToolContext&, const lapilli::Json&);
[[nodiscard]] Result tool_find(const ToolContext&, const lapilli::Json&);
[[nodiscard]] Result tool_callers(const ToolContext&, const lapilli::Json&);
[[nodiscard]] Result tool_callees(const ToolContext&, const lapilli::Json&);
[[nodiscard]] Result tool_impact(const ToolContext&, const lapilli::Json&);
[[nodiscard]] Result tool_domains_suggest(const ToolContext&, const lapilli::Json&);
[[nodiscard]] Result tool_scenes(const ToolContext&, const lapilli::Json&);
[[nodiscard]] Result tool_knowledge_status(const ToolContext&, const lapilli::Json&);
[[nodiscard]] Result tool_knowledge_migration_plan(const ToolContext&, const lapilli::Json&);
[[nodiscard]] Result tool_projects_list(const ToolContext&, const lapilli::Json&);
[[nodiscard]] Result tool_projects_add(const ToolContext&, const lapilli::Json&);
[[nodiscard]] Result tool_projects_analyze(const ToolContext&, const lapilli::Json&);

} // namespace anatomia::mcp
