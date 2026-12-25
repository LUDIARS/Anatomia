#pragma once

#include "redis_client.hpp"
#include "store.hpp"

#include <memory>
#include <optional>
#include <string>

namespace anatomia::cache {

// The injected client bypasses URL parsing and the lazy TCP connection.
struct RedisStoreOptions {
    std::string url{};
    std::string prefix = "anatomia:";
    std::optional<double> ttl_seconds{};
    int connect_timeout_ms = 2000;
    std::shared_ptr<RedisLike> client{};
};
using RedisOptions = RedisStoreOptions;

// The optional shared store degrades to misses and successful no-op writes.
[[nodiscard]] std::shared_ptr<ICacheStore> create_redis_store(
    const RedisOptions& options = RedisOptions{});

} // namespace anatomia::cache
