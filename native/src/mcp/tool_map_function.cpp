#include "mcp/map_support.hpp"
#include "project/query_adapters.hpp"

namespace anatomia::mcp {

Result tool_map_function(const ToolContext& source, const lapilli::Json& args) {
    const auto dir = detail::prepared_cache_dir(source, args);
    if (!dir) return Unexpected{dir.error()};
    const auto anchor = detail::text(args, "anchor");
    if (!anchor) return Unexpected{anchor.error()};
    return detail::prepared(web_cache::find_prepared_function(*dir, *anchor));
}

} // namespace anatomia::mcp
