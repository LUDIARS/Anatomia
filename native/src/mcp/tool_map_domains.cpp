#include "mcp/map_support.hpp"

namespace anatomia::mcp {

Result tool_map_domains(const ToolContext& source, const lapilli::Json& args) {
    const auto dir = detail::prepared_cache_dir(source, args);
    if (!dir) return Unexpected{dir.error()};
    return detail::prepared(web_cache::list_prepared_domains(*dir));
}

} // namespace anatomia::mcp
