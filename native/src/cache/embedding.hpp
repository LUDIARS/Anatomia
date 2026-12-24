#pragma once
#include "obs/mutex.hpp"
#include "store.hpp"

#include <functional>
#include <span>
#include <vector>

namespace anatomia::cache {

// The cache envelope is one vector per text, never a bare array.
struct CachedVector {
    std::vector<double> vector;
};

using Embeddings = std::vector<std::vector<double>>;
using Embedder = std::function<Expected<Embeddings, std::string>(std::span<const std::string>)>;
inline constexpr std::string_view kEmbedCacheVersion = "1";

// Send only missing texts to the model in input order and scatter the vectors back.
[[nodiscard]] Embedder create_cached_embedder(Embedder inner, std::shared_ptr<ICacheStore> cache,
                                              std::string model_id);

// Thread-safety: thread-safe, non-reentrant. One context per running application
// shares the lazily resolved store across providers and analysis requests.
class EmbeddingContext {
public:
    // Reuse the same instrumented store for all models in this context.
    [[nodiscard]] std::shared_ptr<ICacheStore> shared_embedding_cache();

private:
    obs::Mutex mutex_;
    std::shared_ptr<ICacheStore> shared_ __attribute__((guarded_by(mutex_)));
};

} // namespace anatomia::cache
