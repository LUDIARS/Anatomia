#pragma once

#include "common/types.hpp"
#include "supply/error.hpp"

#include <memory>
#include <string_view>

namespace anatomia::cache {
template <class T>
struct CacheStore;
} // namespace anatomia::cache

namespace anatomia::supply {

inline constexpr std::string_view kBundleCacheVersion = "4";
using BundleCache = cache::CacheStore<ContextBundle>;

// Acquire the process-wide cache for the current bundle schema.
[[nodiscard]] SupplyResult<std::shared_ptr<BundleCache>> shared_bundle_cache();

} // namespace anatomia::supply
