// Domain: delivery-surface
// @spec つなぎ方
#pragma once

#include "common/expected.hpp"
#include "service/settings.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace anatomia::service {

struct ServicesOptions {
    LinkSettings settings;
    // The registry and the caches. Empty means the usual place.
    std::optional<std::string> home_dir;
    // Receives neither credentials nor request bodies.
    std::function<void(const std::string&)> log;
    std::string local_name;
    std::string cernere_local_name;
};

// Everything the resident process offers to other services: the operations and the entrance.
// Thread-safety: thread-safe.
class Services {
public:
    [[nodiscard]] static Expected<std::unique_ptr<Services>, std::string> open(
        ServicesOptions options);
    ~Services();
    Services(const Services&) = delete;
    Services& operator=(const Services&) = delete;

    // Whether other services used this process since the last call or still wait for a result.
    [[nodiscard]] bool take_activity() noexcept;

private:
    struct Impl;
    explicit Services(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> impl_;
};

} // namespace anatomia::service
