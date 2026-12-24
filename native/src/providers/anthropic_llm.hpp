// Domain: deterministic-cache
#pragma once

#include "providers/types.hpp"

#include <optional>
#include <string>
#include <string_view>

namespace anatomia::providers {

// Client credentials, model and generation limits for card distillation.
struct AnthropicLlmConfig {
    std::string api_key{};
    std::optional<std::string> model{};
    std::optional<double> max_tokens{};
    UsageHook on_usage{};
};

extern const std::string_view card_distiller_system_prompt;

// Resolve a Claude alias to the model identifier sent to Anthropic.
[[nodiscard]] ProviderResult<std::string> resolve_anthropic_model(std::string_view model = "opus");
// Bind configuration and usage reporting to the card distillation client.
[[nodiscard]] ProviderResult<LLMClient> create_anthropic_llm(const AnthropicLlmConfig& config);

} // namespace anatomia::providers
