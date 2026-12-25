#include "embedding.hpp"

#include "instrumented.hpp"

#include <lapilli/crypto.hpp>

#include <algorithm>
#include <utility>

namespace anatomia::cache {
namespace {
std::optional<CachedVector> cached_vector(const std::optional<lapilli::Json>& value) {
    if (!value || !value->contains("vector")) return std::nullopt;
    const auto& vector = value->at("vector");
    if (!vector.is_array() ||
        !std::ranges::all_of(vector, [](const auto& v) { return v.is_number(); }))
        return std::nullopt;
    return CachedVector{vector.get<std::vector<double>>()};
}
} // namespace

// Send only missing texts to the model in input order and scatter the vectors back.
Embedder create_cached_embedder(Embedder inner, std::shared_ptr<ICacheStore> cache,
                                std::string model_id) {
    return [inner = std::move(inner), cache = std::move(cache), model_id = std::move(model_id)](
               std::span<const std::string> texts) -> Expected<Embeddings, std::string> {
        Embeddings out(texts.size());
        std::vector<std::string> misses;
        std::vector<std::string> keys;
        std::vector<std::size_t> indices;
        for (std::size_t i = 0; i < texts.size(); ++i) {
            auto key =
                versioned_key(lapilli::crypto::sha256_hex(texts[i]), model_id, kEmbedCacheVersion);
            auto found = cached_vector(cache->get(key));
            if (found) {
                out[i] = std::move(found->vector);
            } else {
                misses.push_back(texts[i]);
                keys.push_back(std::move(key));
                indices.push_back(i);
            }
        }
        if (misses.empty()) return out;
        auto fresh = inner(misses);
        if (!fresh) return Unexpected(fresh.error());
        if (fresh->size() != misses.size())
            return Unexpected(std::string("embedding count mismatch"));
        for (std::size_t j = 0; j < indices.size(); ++j) {
            auto& vector = out[indices[j]];
            vector = std::move((*fresh)[j]);
            const auto saved = cache->set(keys[j], {{"vector", vector}});
            if (!saved) return Unexpected(saved.error());
        }
        return out;
    };
}

std::shared_ptr<ICacheStore> EmbeddingContext::shared_embedding_cache() {
    const obs::LockGuard lock(mutex_);
    if (!shared_) {
        const auto resolved = resolve_transcript();
        shared_ = instrument_store(resolve_cache_store(), {.ns = "embedding",
                                                           .transcript = resolved.transcript,
                                                           .session = resolved.session,
                                                           .model = {},
                                                           .counters = {}})
                      .store;
    }
    return shared_;
}
} // namespace anatomia::cache
