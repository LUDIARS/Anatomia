#pragma once

#include <lapilli/http/server.hpp>

#include <cstdint>
#include <functional>
#include <optional>
#include <string_view>

namespace anatomia::web {

enum class LaunchOrigin : std::uint8_t { Local, RemoteClient, Forwarded, CrossOrigin };

// Only direct loopback clients with a local Host and matching Origin may launch Tela.
[[nodiscard]] LaunchOrigin classify_launch_request(const lapilli::http::ServerRequest& request);
// What the user sees for a request that is not local. Empty for a local one.
[[nodiscard]] std::string_view remote_launch_message(LaunchOrigin origin) noexcept;

using LaunchClassifier = std::function<LaunchOrigin(const lapilli::http::ServerRequest&)>;
// A local request continues to the route. No viewer is started at the HTTP boundary.
[[nodiscard]] std::optional<lapilli::http::ServerResponse> launch_refusal(
    const lapilli::http::ServerRequest& request,
    const LaunchClassifier& classify = classify_launch_request);

} // namespace anatomia::web
