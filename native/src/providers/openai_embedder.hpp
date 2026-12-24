// Domain: deterministic-cache
#pragma once

#include "providers/types.hpp"

#include <optional>
#include <string>

namespace anatomia::providers {

// Endpoint, model and optional authorization for a compatible embedding service.
struct OpenAiEmbedderConfig {
    std::string base_url{};
    std::string model{};
    std::optional<std::string> api_key{};
};

// Build a client that associates response vectors with input positions.
[[nodiscard]] EmbeddingClient create_open_ai_embedder(const OpenAiEmbedderConfig& config);

} // namespace anatomia::providers
