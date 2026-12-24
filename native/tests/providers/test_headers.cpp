// Domain: deterministic-cache
#include "providers/concordia_cost.hpp"
#include "providers/contracts/anthropic_model.contract.hpp"
#include "providers/index.hpp"

#include <lapilli/test/check.hpp>

#include <concepts>
#include <string>
#include <variant>
#include <vector>

namespace anatomia::providers {

static_assert(requires(const Providers& clients, const ProviderConfig& config,
                       const ProviderHooks& hooks, const AnthropicLlmConfig& sdk,
                       const OpenAiEmbedderConfig& api, const ConcordiaCostOneShot& cost,
                       const std::vector<std::string>& texts, ModelResolver resolver,
                       ContractSpec spec) {
    { env_config() } -> std::same_as<ProviderResult<ProviderConfig>>;
    { resolve_providers() } -> std::same_as<ProviderResult<Providers>>;
    { resolve_providers(config, hooks) } -> std::same_as<ProviderResult<Providers>>;
    { resolve_anthropic_model() } -> std::same_as<ProviderResult<std::string>>;
    { create_anthropic_llm(sdk) } -> std::same_as<ProviderResult<LLMClient>>;
    { create_claude_cli_llm() } -> std::same_as<ProviderResult<LLMClient>>;
    { create_hash_embedder() } -> std::same_as<EmbeddingClient>;
    { create_open_ai_embedder(api) } -> std::same_as<EmbeddingClient>;
    { clients.llm("prompt") } -> std::same_as<ProviderResult<std::string>>;
    { clients.embed(texts) } -> std::same_as<ProviderResult<std::vector<std::vector<double>>>>;
    { clients.describe() } -> std::same_as<std::string>;
    { report_concordia_cost_one_shot(cost) } -> std::same_as<void>;
    { AnthropicModelContract::post("model") } -> std::same_as<ContractVerdict>;
    { contract(resolver, spec) } -> std::same_as<ModelResolver>;
});

constexpr auto kOfflineSelection =
    "configuration omission and explicit offline selection stay distinct";
LAPILLI_TEST(kOfflineSelection) {
    ProviderConfig config;
    LAPILLI_CHECK(!config.llm_backend);
    config.llm_backend = LlmBackend::Stub;
    config.embed_dim = 0;
    const ProviderResult<ProviderConfig> selected = config;
    LAPILLI_CHECK(selected->llm_backend == LlmBackend::Stub);
    LAPILLI_CHECK(selected->embed_dim.has_value());
    LAPILLI_CHECK_EQ(*selected->embed_dim, 0.0);
}

constexpr auto kCostObservations =
    "cost observations preserve absent, null and zero values independently";
LAPILLI_TEST(kCostObservations) {
    ConcordiaCostOneShot event;
    event.exit_code = nullptr;
    event.duration_ms = 0.0;
    const auto copy = event;
    LAPILLI_CHECK(std::holds_alternative<std::monostate>(copy.model));
    LAPILLI_CHECK(std::holds_alternative<std::nullptr_t>(copy.exit_code));
    LAPILLI_CHECK_EQ(std::get<double>(copy.duration_ms), 0.0);
    LAPILLI_CHECK(!copy.input_tokens.has_value());
}

} // namespace anatomia::providers
