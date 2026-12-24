// Domain: spec-linkage
#pragma once

#include "spec/semantic.hpp"

#include <memory>
#include <string_view>

namespace anatomia::cache {
class ICacheStore;
struct CachedVector;
} // namespace anatomia::cache

namespace anatomia::spec {

using cache::CachedVector;

// The returned client retains its store and partitions per-text entries by embedder version.
[[nodiscard]] EmbeddingClient cached_embedding_client(EmbeddingClient inner,
                                                      std::shared_ptr<cache::ICacheStore> cache,
                                                      std::string_view embedder_id);

} // namespace anatomia::spec
