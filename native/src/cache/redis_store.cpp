#include "redis_store.hpp"

#include "json_order.hpp"

#include <lapilli/json.hpp>

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace anatomia::cache {
namespace {

// Thread-safety: thread-safe with a thread-safe injected client, non-reentrant.
class RedisStore final : public ICacheStore {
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
            const auto value = get_value(key);
            if (!value) return std::nullopt;
            auto normal = value->as_json();
            if (!normal) return std::nullopt;
            return std::move(*normal);
        } catch (...) {
            return std::nullopt;
        }
    }

    std::optional<CacheValue> get_value(std::string_view key) const noexcept override {
        try {
            if (!client_) return std::nullopt;
            const auto raw = client_->get_bytes(prefix_ + std::string(key));
            if (!raw || !*raw) return std::nullopt;
            auto value = CacheValue::parse(
                **raw, {.max_bytes = kRedisStringLimit, .max_elements = kRedisStringLimit});
            if (!value) return std::nullopt;
            return std::move(*value);
        } catch (...) {
            return std::nullopt;
        }
    }

    [[nodiscard]] RedisWrite set(std::string_view key,
                                 const lapilli::Json& value) const noexcept override {
        try {
            if (!client_) return true;
            const auto checked = CacheValue::from_json(value);
            if (!checked) return true;
            return set_value(key, *checked);
        } catch (...) {
            return true;
        }
    }

    RedisWrite set_value(std::string_view key, const CacheValue& value) const noexcept override {
        try {
            if (!client_) return true;
            const auto bytes = value.stringify();
            if (bytes.size() > kRedisStringLimit) return true;
            const auto result = client_->set(prefix_ + std::string(key), bytes, ttl_);
            if (!result) return true; // Optional Redis failures are no-ops.
            return true;
        } catch (...) {
            return true;
        }
    }

private:
    std::string prefix_;
    std::optional<double> ttl_;
    std::shared_ptr<RedisLike> client_;
};

} // namespace

std::shared_ptr<ICacheStore> create_redis_store(const RedisOptions& options) {
    return std::make_shared<RedisStore>(options);
}

} // namespace anatomia::cache
