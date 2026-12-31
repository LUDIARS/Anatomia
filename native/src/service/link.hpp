// Domain: delivery-surface
// @spec つなぎ方 / 認証と認可
#pragma once

#include "common/expected.hpp"
#include "service/settings.hpp"

#include <celeritas/operation.hpp>

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace anatomia::service {

// The name of this service in the Cernere register and on this machine.
inline constexpr const char* kServiceName = "anatomia";

struct LinkOptions {
    LinkSettings settings;
    std::vector<celeritas::Operation> operations;
    // Receives neither credentials nor request bodies.
    std::function<void(const std::string&)> log;
    // Names on this machine. Empty means the service names; tests run several at once.
    std::string local_name;
    std::string cernere_local_name;
};

// The entrance for other services. The register that Cernere sends decides who may connect and
// call. Until the first one arrives, only Cernere itself is let in.
// Thread-safety: thread-safe. Handlers of the operations must outlive the link.
class ServiceLink {
public:
    // Starts listening and keeps a session with Cernere, now or whenever Cernere comes up.
    [[nodiscard]] static Expected<std::unique_ptr<ServiceLink>, std::string> open(
        LinkOptions options);
    // Stops listening and waits for the running handlers.
    ~ServiceLink();
    ServiceLink(const ServiceLink&) = delete;
    ServiceLink& operator=(const ServiceLink&) = delete;

    // The fingerprint of this service's public key, as registered in Cernere.
    [[nodiscard]] const std::string& key_sha256() const noexcept;
    // Whether the session with Cernere is up.
    [[nodiscard]] bool registered() const;
    // The port for other machines, or 0.
    [[nodiscard]] std::uint16_t remote_port() const;
    // Whether an accepted request came since the last call.
    [[nodiscard]] bool take_activity() noexcept;

private:
    struct Impl;
    explicit ServiceLink(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> impl_;
};

} // namespace anatomia::service
