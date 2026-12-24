// Domain: delivery-surface
#include "registry.hpp"

namespace anatomia::mcp {

Result tool_knowledge_migration_plan(const ToolContext&, const lapilli::Json&) {
    return Unexpected(Error{.message = "native ではまだ", .exit_code = 2});
}

} // namespace anatomia::mcp
