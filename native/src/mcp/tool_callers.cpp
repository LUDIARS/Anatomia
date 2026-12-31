#include "project/query_adapters.hpp"

namespace anatomia::mcp {
Result tool_callers(const ToolContext& source, const Json& args) {
    return detail::symbols(source, args, detail::Lookup::Callers);
}
} // namespace anatomia::mcp
