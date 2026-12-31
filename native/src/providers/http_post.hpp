#pragma once

#include "common/expected.hpp"

#include <lapilli/http/client.hpp>

#include <string>
#include <string_view>

namespace anatomia::providers {

// The largest string V8 can hold, which bounds every response and process output in Node.
inline constexpr std::size_t kMaxText = 0x1fffffe8;

// A JSON POST with fetch() defaults: redirects are followed, large bodies are accepted and only
// the connection has a deadline of its own.
[[nodiscard]] lapilli::http::ClientRequest json_post(std::string url, std::string body);

// JSON.parse without the element limit meant for untrusted requests. The failure is the message
// of the SyntaxError in Node.
[[nodiscard]] Expected<lapilli::Json, std::string> parse_json(std::string_view text);
// The json() of a fetch response, which decodes the body first.
[[nodiscard]] Expected<lapilli::Json, std::string> parse_response(std::string_view body);

} // namespace anatomia::providers
