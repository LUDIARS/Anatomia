#pragma once

#include "mcp/registry.hpp"
#include "web_cache/domain_locator_store.hpp"

#include <optional>
#include <string>
#include <string_view>

namespace anatomia::mcp::detail {

// The cache directory of the requested project. These tools never analyze.
[[nodiscard]] Expected<std::string, Error> prepared_cache_dir(const ToolContext& source,
                                                              const lapilli::Json& args);
// An optional string argument.
[[nodiscard]] Expected<std::optional<std::string>, Error> optional_text(const lapilli::Json& args,
                                                                        std::string_view key);
// Forward the message of a failed query.
[[nodiscard]] Result prepared(web_cache::LocatorResult<lapilli::Json> result);

} // namespace anatomia::mcp::detail
