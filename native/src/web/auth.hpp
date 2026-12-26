#pragma once

#include "common/expected.hpp"

#include <lapilli/http/server.hpp>

#include <optional>
#include <string>
#include <string_view>

namespace anatomia::web {

// Trim ECMAScript whitespace. An empty result disables mutation authentication.
[[nodiscard]] std::string resolve_web_token(std::string_view raw);
// Recognize Node bind and socket loopback spellings, including mapped IPv4.
[[nodiscard]] bool is_loopback_host(std::string_view hostname);
// Validate the bind policy before opening a socket and resolve localhost locally.
[[nodiscard]] Expected<std::string, std::string> bind_address(std::string_view hostname,
                                                              std::string_view token);
// Gate every mutation before routing, including requests that would otherwise be 404.
[[nodiscard]] bool mutation_authorized(const lapilli::http::ServerRequest& request,
                                       std::string_view token);

} // namespace anatomia::web
