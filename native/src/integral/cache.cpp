#include "integral/cache.hpp"

#include "cache/store.hpp"

#include <lapilli/crypto.hpp>

namespace anatomia::integral {

std::shared_ptr<IntegralCache> create_integral_cache() { return cache::create_memory_store(); }

Expected<std::string, IntegralError> integral_cache_key(std::string_view judge_input,
                                                        std::string_view fingerprint,
                                                        std::string_view model_id,
                                                        std::string_view prompt_version) {
    std::string content{judge_input};
    content.push_back('\0');
    content.append(fingerprint);
    try {
        return cache::versioned_key(content, model_id, prompt_version);
    } catch (const lapilli::crypto::CryptoError&) {
        return Unexpected{IntegralError::Digest};
    }
}

} // namespace anatomia::integral
