#pragma once

#include "providers/types.hpp"
#include "supply/error.hpp"

#include <memory>
#include <string>

namespace anatomia::cache {
class ICacheStore;
} // namespace anatomia::cache

namespace anatomia::supply {

// The model clients and the card store of one server, resolved once from the environment.
// Model usage and card lookups are logged under the session of the request being served.
struct VerifySession {
    providers::Providers providers;
    std::shared_ptr<cache::ICacheStore> card_cache;
    // Whether ANATOMIA_CACHE_LOG selected a log, and the session of requests that name none.
    bool measured = false;
    std::string session;
};

// Build independent clients. A bad provider setting is a failure.
[[nodiscard]] SupplyResult<std::shared_ptr<const VerifySession>> resolve_verify_session();
// Share one session between all requests of a process.
[[nodiscard]] SupplyResult<std::shared_ptr<const VerifySession>> shared_verify_session();

} // namespace anatomia::supply
