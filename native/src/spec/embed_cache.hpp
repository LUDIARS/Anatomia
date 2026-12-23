#pragma once

#include "spec/semantic.hpp"

#include <memory>
#include <string_view>

namespace anatomia::cache {
template <class Value>
struct CacheStore;
struct CachedVector;
} // namespace anatomia::cache

namespace anatomia::spec {

using cache::CachedVector;

// The returned client retains its store and partitions per-text entries by embedder version.
[[nodiscard]] EmbeddingClient cached_embedding_client(
    EmbeddingClient inner, std::shared_ptr<cache::CacheStore<CachedVector>> cache,
    std::string_view embedder_id);

} // namespace anatomia::spec
