#pragma once

#include <lapilli/http/server.hpp>

#include <span>
#include <string>
#include <string_view>

namespace anatomia::web {

// All views refer to the generated table's string literals.
struct RouteView {
    std::string_view method;
    std::string_view path;
};

// Enumerate stable Hono route templates in registration order.
[[nodiscard]] std::span<const RouteView> routes() noexcept;
// Decode a path without promoting escaped separators to route delimiters.
[[nodiscard]] std::string request_path(std::string_view raw);
// Resolve a method and path to a template. An empty view denotes no match.
[[nodiscard]] RouteView match_route(std::string_view method, std::string_view path) noexcept;
// Serve a matched request or the HTTP error response for an unmatched route.
[[nodiscard]] lapilli::http::ServerResponse dispatch(RouteView route,
                                                     const lapilli::http::ServerRequest& request);

} // namespace anatomia::web
