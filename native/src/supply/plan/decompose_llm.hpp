#pragma once

#include "providers/types.hpp"
#include "supply/error.hpp"
#include "supply/plan/decompose_fallback.hpp"

#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace anatomia::supply {

// The pinned model role, resolved once for this process.
[[nodiscard]] const std::string& plan_model();
inline constexpr int kPlanLlmTimeoutMs = 60000;

// Model and CLI overrides or an injected client for task decomposition.
struct LlmDecomposeOptions {
    std::optional<std::string> model;
    std::optional<std::string> bin;
    std::optional<double> timeout_ms;
    providers::LLMClient llm;
};

// Describe the task and candidate domains to the decomposition client.
[[nodiscard]] std::string build_decompose_prompt(std::string_view task,
                                                 std::span<const PlanDomainCandidate> candidates);
// Request and validate a decomposition using the supplied client options.
[[nodiscard]] SupplyResult<Decomposition> decompose_with_llm(
    std::string_view task, std::span<const PlanDomainCandidate> candidates,
    const LlmDecomposeOptions& options = LlmDecomposeOptions{});
// Validate the response against known repository and domain candidates.
[[nodiscard]] SupplyResult<Decomposition> parse_decomposition(
    std::string_view answer, std::span<const PlanDomainCandidate> candidates);

} // namespace anatomia::supply
