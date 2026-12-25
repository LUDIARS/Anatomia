// @spec ドメインカード（LLM 蒸留）
#include "domains/core/provider.hpp"

#include <utility>
namespace anatomia::domains {
std::string_view to_string(DomainError error) noexcept {
    switch (error) {
        case DomainError::ReservedName: return "reserved name";
        case DomainError::InvalidDefinition: return "invalid definition";
        case DomainError::InvalidBuiltinSelection: return "invalid builtin selection";
        case DomainError::InvalidPreset: return "invalid preset";
        case DomainError::InvalidRegex: return "invalid regex";
        case DomainError::InvalidTemplate: return "invalid template";
        case DomainError::UnknownTemplate: return "unknown template";
        case DomainError::PolicyOwnership: return "policy ownership";
        case DomainError::GraphQuery: return "graph query";
        case DomainError::ReadFailed: return "read failed";
        case DomainError::DigestFailed: return "digest failed";
        case DomainError::CacheFailed: return "cache failed";
        case DomainError::CompletionFailed: return "completion failed";
    }
    return {};
}
std::string to_string(const DomainDiagnostic& diagnostic) { return diagnostic.message; }
LLMClient adapt_completion_client(providers::LLMClient client, ProviderObserver observe) {
    return [client = std::move(client), observe = std::move(observe)](
               std::string_view input) -> Expected<std::string, DomainDiagnostic> {
        auto result = client(input);
        if (!result) {
            if (observe) observe(result.error());
            return Unexpected(
                DomainDiagnostic{DomainError::CompletionFailed, result.error().message});
        }
        return std::move(*result);
    };
}
} // namespace anatomia::domains
