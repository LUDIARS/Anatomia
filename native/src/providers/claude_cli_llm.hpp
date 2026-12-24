// Domain: deterministic-cache
#pragma once

#include "providers/types.hpp"

#include <optional>
#include <string>
#include <vector>

namespace anatomia::providers {

// Process, model, system prompt and deadline for a single Claude invocation.
struct ClaudeCliLlmConfig {
    std::optional<std::string> model{};
    std::optional<std::string> bin{};
    std::optional<std::vector<std::string>> bin_args{};
    std::optional<std::string> system_prompt{};
    std::optional<double> timeout_ms{};
    UsageHook on_usage{};
};

// Construct the client that runs one local CLI process per prompt.
[[nodiscard]] ProviderResult<LLMClient> create_claude_cli_llm(
    const ClaudeCliLlmConfig& config = ClaudeCliLlmConfig{});

} // namespace anatomia::providers
