#pragma once

#include "redis_client.hpp"

#include <lapilli/process.hpp>

#include <memory>
#include <string>
#include <string_view>

namespace anatomia::cache {

// Thread-safety: thread-safe with a thread-safe injected client, non-reentrant.
class IResultTextStore {
public:
    IResultTextStore() = default;
    IResultTextStore(const IResultTextStore&) = delete;
    IResultTextStore& operator=(const IResultTextStore&) = delete;
    IResultTextStore(IResultTextStore&&) = delete;
    IResultTextStore& operator=(IResultTextStore&&) = delete;
    virtual ~IResultTextStore() noexcept = default;

    // Read serialized text unchanged, retaining the distinction between nil and empty.
    [[nodiscard]] virtual RedisRead get(std::string_view key) const noexcept = 0;
    // Store serialized text for the configured retention period.
    [[nodiscard]] virtual RedisWrite set(std::string_view key,
                                         std::string_view value) const noexcept = 0;
};
using ResultTextStore = IResultTextStore;

// The client owns lazy connection creation, command deadlines and reconnection.
class RedisTextStore final : public ResultTextStore {
public:
    // A shared client retains its own deadline and reconnection policy.
    explicit RedisTextStore(std::shared_ptr<RedisTextClient> client, double ttl_seconds = 3600);
    // Mask client-specific errors on GET.
    [[nodiscard]] RedisRead get(std::string_view key) const noexcept override;
    // Apply EX to each result, including an empty value.
    [[nodiscard]] RedisWrite set(std::string_view key,
                                 std::string_view value) const noexcept override;

private:
    std::shared_ptr<RedisTextClient> client_;
    double ttl_seconds_;
};

using ResolvedResultRedis = Expected<std::shared_ptr<ResultTextStore>, std::string>;

// Empty opt-in gives a successful null store. The card cache's settings are independent.
[[nodiscard]] ResolvedResultRedis resolve_result_redis(const lapilli::process::EnvList& env,
                                                       int timeout_ms = 1000) noexcept;
// Capture the current process environment at the time of resolution.
[[nodiscard]] ResolvedResultRedis resolve_result_redis() noexcept;

} // namespace anatomia::cache
