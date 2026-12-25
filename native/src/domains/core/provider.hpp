#pragma once
#include "domains/core/card.hpp"
#include "providers/types.hpp"
namespace anatomia::domains {
// The observer receives the provider's original category and full diagnostic before conversion.
using ProviderObserver = std::function<void(const providers::ProviderFailure&)>;
// Deliver original provider diagnostics before mapping them to completion failures.
[[nodiscard]] LLMClient adapt_completion_client(providers::LLMClient client,
                                                ProviderObserver observe);
// Keep embedded NULs in the CLI diagnostic.
[[nodiscard]] std::string to_string(const DomainDiagnostic& diagnostic);
} // namespace anatomia::domains
