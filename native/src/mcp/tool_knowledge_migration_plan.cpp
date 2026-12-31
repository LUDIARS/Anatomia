// @implements SPEC-knowledge-adapter-migration
#include "knowledge/application/service.hpp"
#include "knowledge/json.hpp"
#include "project/query_adapters.hpp"

namespace anatomia::mcp {
Result tool_knowledge_migration_plan(const ToolContext& source, const Json& args) {
    return detail::with_knowledge(source, args, [](auto& service) -> Result {
        const auto plan = service.plan_legacy_migration();
        if (!plan) return Unexpected{Error{plan.error().message}};
        return knowledge::encode(*plan);
    });
}
} // namespace anatomia::mcp
