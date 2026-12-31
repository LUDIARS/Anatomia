#include "project/query_adapters.hpp"

namespace anatomia::mcp {
Result tool_callees(const ToolContext& source, const Json& args) {
    return detail::symbols(source, args, detail::Lookup::Callees);
}
} // namespace anatomia::mcp
