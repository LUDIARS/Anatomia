#pragma once

#include "../common/expected.hpp"

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace anatomia::cache {

// Redis' maximum string size in bytes, distinct from the size of a local cache file.
inline constexpr std::size_t kRedisStringLimit = 512U << 20;

using RedisRead = Expected<std::optional<std::string>, std::string>;
using RedisWrite = Expected<bool, std::string>;

// Thread-safety: thread-safe, non-reentrant. The RESP client serializes commands on one socket.
// Injected clients must provide the same guarantee when a store is shared between threads.
class IRedisLike {
public:
    IRedisLike() = default;
    IRedisLike(const IRedisLike&) = delete;
    IRedisLike& operator=(const IRedisLike&) = delete;
    IRedisLike(IRedisLike&&) = delete;
    IRedisLike& operator=(IRedisLike&&) = delete;
    virtual ~IRedisLike() noexcept = default;

    // GET returns a missing value separately from a transport error.
    [[nodiscard]] virtual RedisRead get(std::string_view key) noexcept = 0;
    // JSON consumers must validate the original bytes before any text replacement.
    [[nodiscard]] virtual RedisRead get_bytes(std::string_view key) noexcept { return get(key); }
    // SET optionally applies the EX TTL in seconds.
    [[nodiscard]] virtual RedisWrite set(std::string_view key, std::string_view value,
                                         std::optional<double> ttl_seconds) noexcept = 0;
};
using RedisLike = IRedisLike;
using RedisTextClient = RedisLike;

enum class RedisReconnect { Never, NextRequest };

// Validates the URL without starting socket work. Failures never include credentials.
[[nodiscard]] Expected<std::shared_ptr<RedisLike>, std::string> create_redis_client(
    std::string_view url, int timeout_ms, RedisReconnect reconnect) noexcept;

} // namespace anatomia::cache
