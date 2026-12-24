// Domain: deterministic-cache
#pragma once

#include "providers/types.hpp"

namespace anatomia::providers {

// Keep the JS Number input until the client applies its dimension rules.
[[nodiscard]] EmbeddingClient create_hash_embedder(double dim = 256);

} // namespace anatomia::providers
