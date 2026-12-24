#include "redis_store.hpp"
#include "store.hpp"

#include <lapilli/js_math.hpp>
#include <lapilli/text.hpp>

#include <cmath>

namespace anatomia::cache {
using lapilli::process::env_get;
using lapilli::text::js_trim;

std::shared_ptr<ICacheStore> resolve_cache_store(const lapilli::process::EnvList& env) {
    RedisOptions options;
    options.url = js_trim(env_get(env, "ANATOMIA_CACHE_REDIS").value_or(""));
    if (!options.url.empty()) {
        const auto ttl =
            lapilli::js_math::js_to_number(env_get(env, "ANATOMIA_CACHE_REDIS_TTL").value_or(""));
        if (std::isfinite(ttl) && ttl > 0) options.ttl_seconds = ttl;
        return create_redis_store(options);
    }
    const auto dir = js_trim(env_get(env, "ANATOMIA_CACHE_DIR").value_or(""));
    return dir.empty() ? create_memory_store() : create_file_store(dir);
}

std::string describe_cache_backend(const lapilli::process::EnvList& env) {
    const auto redis = env_get(env, "ANATOMIA_CACHE_REDIS").value_or("");
    if (!js_trim(redis).empty()) return "redis(" + redis + ")";
    const auto dir = env_get(env, "ANATOMIA_CACHE_DIR").value_or("");
    return js_trim(dir).empty() ? "memory" : "file(" + dir + ")";
}
} // namespace anatomia::cache
