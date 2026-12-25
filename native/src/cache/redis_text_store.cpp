#include "redis_text_store.hpp"

#include <lapilli/js_math.hpp>
#include <lapilli/text.hpp>

#include <memory>
#include <string>
#include <string_view>
#include <utility>

namespace anatomia::cache {
namespace {

constexpr std::string_view kUnavailable = "Redis result cache unavailable";
constexpr std::string_view kInvalidUrl = "Invalid ANATOMIA_RESULT_CACHE_REDIS";

// Preserve nil and move large payloads without copying. Never return raw server errors.
template <class T>
[[nodiscard]] Expected<T, std::string> mask_error(Expected<T, std::string> result) {
    if (!result) return Unexpected(std::string(kUnavailable));
    return result;
}

} // namespace

RedisTextStore::RedisTextStore(std::shared_ptr<RedisTextClient> client, double ttl_seconds)
    : client_(std::move(client)), ttl_seconds_(ttl_seconds) {}

RedisRead RedisTextStore::get(std::string_view key) const noexcept {
    if (client_) return mask_error(client_->get(key));
    return Unexpected(std::string(kUnavailable));
}

RedisWrite RedisTextStore::set(std::string_view key, std::string_view value) const noexcept {
    if (client_) return mask_error(client_->set(key, value, ttl_seconds_));
    return Unexpected(std::string(kUnavailable));
}

ResolvedResultRedis resolve_result_redis(const lapilli::process::EnvList& env,
                                         int timeout_ms) noexcept {
    try {
        const auto url = lapilli::text::js_trim(
            lapilli::process::env_get(env, "ANATOMIA_RESULT_CACHE_REDIS").value_or(""));
        if (url.empty()) {
            return std::shared_ptr<ResultTextStore>{};
        }
        const auto client = create_redis_client(url, timeout_ms, RedisReconnect::NextRequest);
        if (!client) {
            return Unexpected(client.error());
        }
        const auto ttl = lapilli::process::env_get(env, "ANATOMIA_RESULT_CACHE_TTL_SECONDS");
        const double seconds = ttl ? lapilli::js_math::js_to_number(*ttl) : 3600;
        if (!lapilli::js_math::js_is_safe_integer(seconds) || seconds <= 0) {
            return Unexpected(
                std::string("ANATOMIA_RESULT_CACHE_TTL_SECONDS must be a positive integer"));
        }
        return std::shared_ptr<ResultTextStore>(std::make_shared<RedisTextStore>(*client, seconds));
    } catch (...) {
        return Unexpected(std::string(kInvalidUrl));
    }
}

ResolvedResultRedis resolve_result_redis() noexcept {
    try {
        return resolve_result_redis(lapilli::process::current_environment());
    } catch (...) {
        return Unexpected(std::string(kInvalidUrl));
    }
}

} // namespace anatomia::cache
