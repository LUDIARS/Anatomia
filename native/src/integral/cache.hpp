// Domain: integral-search
#pragma once

#include "common/expected.hpp"
#include "integral/types.hpp"

#include <memory>
#include <string>
#include <string_view>

namespace anatomia::cache {
class ICacheStore;
} // namespace anatomia::cache

namespace anatomia::integral {

// Store the search bundle and scope decision as a single replayable unit.
struct CachedIntegral {
    IntegralResult result;
    ScopeDecision decision;
};

// The shared store holds JSON. Only the integral layer interprets it as CachedIntegral.
using IntegralCache = cache::ICacheStore;

// Allocate a fresh, empty in-memory path cache.
[[nodiscard]] std::shared_ptr<IntegralCache> create_integral_cache();
// Include the exact prompt, project fingerprint, model and prompt version.
[[nodiscard]] Expected<std::string, IntegralError> integral_cache_key(
    std::string_view judge_input, std::string_view fingerprint, std::string_view model_id,
    std::string_view prompt_version);

} // namespace anatomia::integral
