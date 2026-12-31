// @spec feature: context 供給（ContextBundle / landing / impact）
#include "supply/cache.hpp"

#include "cache/instrumented.hpp"
#include "cache/store.hpp"

#include <exception>

namespace anatomia::supply {
SupplyResult<std::shared_ptr<BundleCache>> shared_bundle_cache() {
    try {
        // Resolved once, so that every request of a warm server reuses the same store.
        static const std::shared_ptr<BundleCache> shared = [] {
            const auto log = cache::resolve_transcript();
            return cache::instrument_store(cache::resolve_cache_store(),
                                           {.ns = "bundle",
                                            .transcript = log.transcript,
                                            .session = log.session,
                                            .model = std::nullopt,
                                            .counters = nullptr})
                .store;
        }();
        return shared;
    } catch (const std::exception& error) {
        return Unexpected{SupplyFailure{SupplyError::Cache, error.what()}};
    }
}
} // namespace anatomia::supply
