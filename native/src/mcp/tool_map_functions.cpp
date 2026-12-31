#include "mcp/map_support.hpp"
#include "project/query_adapters.hpp"

#include <lapilli/json.hpp>

#include <utility>

namespace anatomia::mcp {
namespace {
Expected<std::optional<double>, Error> optional_number(const lapilli::Json& args,
                                                       std::string_view key) {
    if (!args.contains(key)) return std::optional<double>{};
    const auto& value = args.at(key);
    if (!value.is_number()) return Unexpected{Error{std::string{key} + " must be a number"}};
    return std::optional{lapilli::json::js_number_value(value)};
}
} // namespace

Result tool_map_functions(const ToolContext& source, const lapilli::Json& args) {
    const auto dir = detail::prepared_cache_dir(source, args);
    if (!dir) return Unexpected{dir.error()};
    const auto domain = detail::text(args, "domainId");
    if (!domain) return Unexpected{domain.error()};
    auto limit = optional_number(args, "limit");
    if (!limit) return Unexpected{limit.error()};
    auto offset = optional_number(args, "offset");
    if (!offset) return Unexpected{offset.error()};
    auto layer = detail::optional_text(args, "layer");
    if (!layer) return Unexpected{layer.error()};
    auto name = detail::optional_text(args, "name");
    if (!name) return Unexpected{name.error()};
    return detail::prepared(
        web_cache::list_prepared_functions(*dir, {.domain_id = std::string{*domain},
                                                  .limit = *limit,
                                                  .offset = *offset,
                                                  .layer = std::move(*layer),
                                                  .name = std::move(*name)}));
}

} // namespace anatomia::mcp
