// @spec Semantic リンク
#include "spec/provider.hpp"

#include <utility>
namespace anatomia::spec {
std::string_view to_string(SpecError error) noexcept {
    switch (error) {
        case SpecError::MissingEndpoints: return "missing endpoints";
        case SpecError::UnknownClause: return "unknown clause";
        case SpecError::InvalidThreshold: return "invalid threshold";
        case SpecError::MalformedLinks: return "malformed links";
        case SpecError::MalformedStability: return "malformed stability";
        case SpecError::ReadFailed: return "read failed";
        case SpecError::WriteFailed: return "write failed";
        case SpecError::DigestFailed: return "digest failed";
        case SpecError::EmbeddingFailed: return "embedding failed";
        case SpecError::CacheFailed: return "cache failed";
        case SpecError::LinkFailed: return "link failed";
    }
    return {};
}
std::string to_string(const SpecDiagnostic& diagnostic) { return diagnostic.message; }
EmbeddingClient adapt_embedding_client(providers::EmbeddingClient client,
                                       ProviderObserver observe) {
    return [client = std::move(client),
            observe = std::move(observe)](std::span<const std::string> input)
               -> Expected<std::vector<std::vector<double>>, SpecDiagnostic> {
        auto result = client(input);
        if (!result) {
            if (observe) observe(result.error());
            return Unexpected(SpecDiagnostic{SpecError::EmbeddingFailed, result.error().message});
        }
        return std::move(*result);
    };
}
} // namespace anatomia::spec
