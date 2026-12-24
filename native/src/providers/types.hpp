// Domain: deterministic-cache
#pragma once

#include "providers/error.hpp"

#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::cache {
struct LlmUsage;
} // namespace anatomia::cache

namespace anatomia::providers {

using LLMClient = std::function<ProviderResult<std::string>(std::string_view)>;
using EmbeddingClient =
    std::function<ProviderResult<std::vector<std::vector<double>>>(std::span<const std::string>)>;
using UsageHook = std::function<void(const cache::LlmUsage&)>;

// Selected clients and the model identities used to partition cached results.
struct Providers {
    LLMClient llm;
    EmbeddingClient embed;
    std::string llm_model_id;
    std::string embed_model_id;
    std::function<std::string()> describe;
};

enum class LlmBackend { Anthropic, ClaudeCli, Stub };

// Backend overrides with absence preserved for default selection.
struct ProviderConfig {
    std::optional<LlmBackend> llm_backend{};
    std::optional<std::string> anthropic_api_key{};
    std::optional<std::string> llm_model{};
    std::optional<std::string> claude_bin{};
    std::optional<std::string> embed_base_url{};
    std::optional<std::string> embed_api_key{};
    std::optional<std::string> embed_model{};
    std::optional<double> embed_dim{};
};

} // namespace anatomia::providers
