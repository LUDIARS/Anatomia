// Domain: delivery-surface
// @spec つなぎ方
#pragma once

#include "common/expected.hpp"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::service {

// What this service needs to meet other services. The key and the secret never reach a log.
struct LinkSettings {
    struct Listen {
        std::string address;
        std::uint16_t port = 0;
    };
    std::string private_key_pem;
    std::string client_id;
    std::string client_secret;
    // Fingerprints of the Cernere key, two while it is being replaced.
    std::vector<std::string> cernere_keys;
    // Empty while Cernere runs on this machine.
    std::string cernere_url;
    std::optional<Listen> listen;
};

using ReadVariable = std::function<std::optional<std::string>(std::string_view name)>;

// Nothing is set: no value, and the entrance stays shut. A partial or unreadable setting is an
// error that names the variable and never repeats its value.
[[nodiscard]] Expected<std::optional<LinkSettings>, std::string> read_link_settings(
    const ReadVariable& read);
// Read the process environment, then drop the secrets from it so that children do not inherit them.
// Call before any other thread starts.
[[nodiscard]] Expected<std::optional<LinkSettings>, std::string> take_link_settings();

} // namespace anatomia::service
