// @spec 実 LLM / embedder（任意）
#include "providers/error.hpp"

namespace anatomia::providers {
std::string to_string(ProviderError error) {
    switch (error) {
        case ProviderError::Configuration: return "invalid provider configuration";
        case ProviderError::Model: return "model resolution failed";
        case ProviderError::Transport: return "provider request failed";
        case ProviderError::Response: return "invalid provider response";
        case ProviderError::Process: return "provider process failed";
        case ProviderError::Embedding: return "embedding failed";
    }
    return {};
}
} // namespace anatomia::providers
