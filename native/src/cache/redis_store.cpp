#include "redis_store.hpp"

#include "json_order.hpp"

#include <lapilli/json.hpp>

#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace anatomia::cache {
namespace {

// Thread-safety: thread-safe with a thread-safe injected client, non-reentrant.
class RedisStore final : public CacheStore {
public:
    explicit RedisStore(const RedisOptions& options)
        : prefix_(options.prefix), ttl_(options.ttl_seconds), client_(options.client) {
        if (ttl_ && !(*ttl_ > 0)) {
            ttl_.reset();
        }
        if (!client_) {
            const auto connection =
                create_redis_client(options.url.empty() ? "redis://localhost" : options.url,
                                    options.connect_timeout_ms, RedisReconnect::Never);
            if (connection) {
                client_ = *connection;
            }
        }
    }

    [[nodiscard]] std::optional<lapilli::Json> get(std::string_view key) const noexcept override {
        try {
            if (!client_) {
                return std::nullopt;
            }
            const auto raw = client_->get(prefix_ + std::string(key));
            if (!raw || !*raw || (**raw).starts_with("\xEF\xBB\xBF")) {
                return std::nullopt;
            }
            return lapilli::json::try_parse(
                **raw, {.max_bytes = kRedisStringLimit, .max_elements = kRedisStringLimit});
        } catch (...) {
            // Unreadable cached data is a miss. Keep the analysis independent of Redis.
            return std::nullopt;
        }
    }

    [[nodiscard]] RedisWrite set(std::string_view key,
                                 const lapilli::Json& value) const noexcept override {
        try {
            if (client_) {
                const auto result =
                    client_->set(prefix_ + std::string(key),
                                 lapilli::json::stringify(ordered_json(value)), ttl_);
                if (!result) {
                    return true; // CacheStore treats a failed optional write as a no-op.
                }
            }
            return true;
        } catch (...) {
            return true; // Encoding errors have the same optional-cache contract.
        }
    }

private:
    std::string prefix_;
    std::optional<double> ttl_;
    std::shared_ptr<RedisLike> client_;
};

} // namespace

std::shared_ptr<CacheStore> create_redis_store(const RedisOptions& options) {
    return std::make_shared<RedisStore>(options);
}

} // namespace anatomia::cache
