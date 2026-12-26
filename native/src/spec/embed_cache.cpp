#include "spec/embed_cache.hpp"

#include "cache/embedding.hpp"

#include <utility>
namespace anatomia::spec {
EmbeddingClient cached_embedding_client(EmbeddingClient inner,
                                        std::shared_ptr<cache::ICacheStore> cache,
                                        std::string_view embedder_id) {
    auto adapter =
        [client = std::move(inner)](
            std::span<const std::string> texts) -> Expected<cache::Embeddings, std::string> {
        auto result = client(texts);
        if (!result) return Unexpected(result.error().message);
        return std::move(*result);
    };
    auto cached = cache::create_cached_embedder(std::move(adapter), std::move(cache),
                                                std::string(embedder_id));
    return [client = std::move(cached)](
               std::span<const std::string> texts) -> Expected<cache::Embeddings, SpecDiagnostic> {
        auto result = client(texts);
        if (!result) return Unexpected(SpecDiagnostic{SpecError::EmbeddingFailed, result.error()});
        return std::move(*result);
    };
}
} // namespace anatomia::spec
