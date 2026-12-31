// @spec 実 LLM / embedder（任意）
#include "providers/contracts/anthropic_model.contract.hpp"

#include <lapilli/one_shot.hpp>

namespace anatomia::providers {
ContractVerdict AnthropicModelContract::post(std::string_view result,
                                             std::optional<std::string_view> model) {
    const auto resolved = lapilli::one_shot::resolve_model(std::string{model.value_or("opus")},
                                                           lapilli::one_shot::Provider::claude,
                                                           lapilli::process::current_environment());
    if (result.starts_with("claude-") && result == resolved) return std::nullopt;
    return "Anthropic SDK model differs from the resolved Claude model ID";
}
} // namespace anatomia::providers
