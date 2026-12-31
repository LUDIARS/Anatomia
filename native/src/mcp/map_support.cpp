#include "mcp/map_support.hpp"

#include "project/cache.hpp"
#include "project/query_adapters.hpp"

#include <utility>

namespace anatomia::mcp::detail {

Expected<std::string, Error> prepared_cache_dir(const ToolContext& source,
                                                const lapilli::Json& args) {
    const auto project = project_id(args);
    if (!project) return Unexpected{project.error()};
    if (source.manager == nullptr)
        return Unexpected{Error{"prepared domain map requires project manager"}};
    const auto id = source.manager->resolve_id(*project);
    if (!id) return Unexpected{Error{id.error().message}};
    auto dir = source.manager->cache().dir_for(*id);
    if (!dir) return Unexpected{Error{dir.error().message}};
    return std::move(*dir);
}

Expected<std::optional<std::string>, Error> optional_text(const lapilli::Json& args,
                                                          std::string_view key) {
    if (!args.contains(key)) return std::optional<std::string>{};
    const auto value = text(args, key);
    if (!value) return Unexpected{value.error()};
    return std::optional{std::string{*value}};
}

Result prepared(web_cache::LocatorResult<lapilli::Json> result) {
    if (!result) return Unexpected{Error{result.error().message}};
    return std::move(*result);
}

} // namespace anatomia::mcp::detail
