// Domain: supply-verify
#pragma once

#include "supply/error.hpp"

#include <memory>
#include <string_view>

namespace anatomia::cache {
class ICacheStore;
} // namespace anatomia::cache

namespace anatomia::supply {

inline constexpr std::string_view kBundleCacheVersion = "4";
// The shared store holds JSON. Bundle assembly owns the versioned ContextBundle shape.
using BundleCache = cache::ICacheStore;

// Acquire the process-wide cache for the current bundle schema.
[[nodiscard]] SupplyResult<std::shared_ptr<BundleCache>> shared_bundle_cache();

} // namespace anatomia::supply
