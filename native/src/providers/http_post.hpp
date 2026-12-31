#pragma once

#include <lapilli/http/client.hpp>

#include <string>

namespace anatomia::providers {

// The largest string V8 can hold, which bounds every response and process output in Node.
inline constexpr std::size_t kMaxText = 0x1fffffe8;

// A JSON POST with fetch() defaults: redirects are followed, large bodies are accepted and only
// the connection has a deadline of its own.
[[nodiscard]] lapilli::http::ClientRequest json_post(std::string url, std::string body);

// Parse a response without the element limit meant for untrusted requests.
[[nodiscard]] lapilli::Json parse_response(const std::string& body);

} // namespace anatomia::providers
