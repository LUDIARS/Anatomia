#pragma once

#include <lapilli/http/server.hpp>

#include <cstdint>
#include <optional>

namespace anatomia::web {

enum class LaunchOrigin : std::uint8_t { Local, RemoteClient, Forwarded, CrossOrigin };

// Only direct loopback clients with a local Host and matching Origin may launch Tela.
[[nodiscard]] LaunchOrigin classify_launch_request(const lapilli::http::ServerRequest& request);
// A local request continues to the route. No viewer is started at the HTTP boundary.
[[nodiscard]] std::optional<lapilli::http::ServerResponse> launch_refusal(
    const lapilli::http::ServerRequest& request);

} // namespace anatomia::web
