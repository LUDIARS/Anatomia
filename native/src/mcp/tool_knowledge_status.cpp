// @implements SPEC-knowledge-adapter-migration
#include "knowledge/application/service.hpp"
#include "knowledge/json.hpp"
#include "project/query_adapters.hpp"

namespace anatomia::mcp {
Result tool_knowledge_status(const ToolContext& source, const Json& args) {
    return detail::with_knowledge(source, args, [](auto& service) -> Result {
        const auto status = service.status();
        if (!status) return Unexpected{Error{status.error().message}};
        return knowledge::encode(*status);
    });
}
} // namespace anatomia::mcp
