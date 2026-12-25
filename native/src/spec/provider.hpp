#pragma once
#include "providers/types.hpp"
#include "spec/semantic.hpp"
namespace anatomia::spec {
// The observer receives the provider's original category and full diagnostic before conversion.
using ProviderObserver = std::function<void(const providers::ProviderFailure&)>;
// Forward a full provider failure before mapping it to an embedding diagnostic.
[[nodiscard]] EmbeddingClient adapt_embedding_client(providers::EmbeddingClient client,
                                                     ProviderObserver observe);
// Keep embedded NULs in the CLI diagnostic.
[[nodiscard]] std::string to_string(const SpecDiagnostic& diagnostic);
} // namespace anatomia::spec
