// Domain: deterministic-cache
#pragma once

#include "providers/anthropic_llm.hpp"
#include "providers/claude_cli_llm.hpp"
#include "providers/hash_embedder.hpp"
#include "providers/openai_embedder.hpp"
#include "providers/types.hpp"

#include <optional>

namespace anatomia::providers {

// Optional observations shared by clients during provider selection.
struct ProviderHooks {
    UsageHook on_usage;
};

// Read provider overrides from the process environment.
[[nodiscard]] ProviderResult<ProviderConfig> env_config();
// An omitted config reads the environment. An explicit empty config is independent of it.
[[nodiscard]] ProviderResult<Providers> resolve_providers(
    const std::optional<ProviderConfig>& config = std::nullopt,
    const ProviderHooks& hooks = ProviderHooks{});

} // namespace anatomia::providers
