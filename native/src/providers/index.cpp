// @spec 実 LLM / embedder（任意）
#include "providers/index.hpp"

#include "cache/transcript.hpp"
#include "common/types.hpp"

#include <lapilli/js_math.hpp>
#include <lapilli/one_shot.hpp>
#include <lapilli/text.hpp>

#include <cmath>
#include <utility>

namespace anatomia::providers {
namespace {
constexpr std::string_view kDefaultEmbedModel = "text-embedding-3-small";
constexpr double kDefaultEmbedDim = 256;

struct SelectedLlm {
    LLMClient client;
    std::string model_id;
};

Unexpected<ProviderFailure> failure(ProviderError code, std::string message) {
    return Unexpected{ProviderFailure{code, std::move(message)}};
}

// A minimal valid card derived from the prompt, for deliberately offline runs.
ProviderResult<std::string> stub_card(std::string_view prompt) {
    std::string domain = "domain";
    for (auto line : lapilli::text::js_split(prompt, "\n")) {
        if (line.ends_with('\r')) line.pop_back();
        if (!line.starts_with("Domain:")) continue;
        domain = lapilli::text::js_trim(std::string_view{line}.substr(7));
        break;
    }
    if (domain.empty()) domain = "domain";
    return lapilli::json::stringify(
        Json{{"summary",
              "(" + domain + ") offline stub card — set ANTHROPIC_API_KEY for a real summary."},
             {"rules", Json::array()},
             {"specRefs", Json::array()},
             {"complexity", "medium"}});
}

ProviderResult<std::optional<LlmBackend>> parse_backend(const std::optional<std::string>& raw) {
    if (!raw) return std::optional<LlmBackend>{};
    if (*raw == "anthropic") return std::optional{LlmBackend::Anthropic};
    if (*raw == "claude-cli") return std::optional{LlmBackend::ClaudeCli};
    if (*raw == "stub") return std::optional{LlmBackend::Stub};
    return failure(ProviderError::Configuration,
                   "ANATOMIA_LLM_BACKEND=\"" + *raw +
                       "\" is not a valid backend (anthropic | claude-cli | stub).");
}

// An explicit choice wins. The stub is never inferred from a missing key.
LlmBackend choose_backend(const ProviderConfig& config) {
    if (config.llm_backend) return *config.llm_backend;
    const bool keyed = config.anthropic_api_key && !config.anthropic_api_key->empty();
    return keyed ? LlmBackend::Anthropic : LlmBackend::ClaudeCli;
}

ProviderResult<SelectedLlm> select_anthropic(const ProviderConfig& config, const UsageHook& usage) {
    if (!config.anthropic_api_key || config.anthropic_api_key->empty())
        return failure(ProviderError::Configuration,
                       "LLM backend \"anthropic\" requires ANTHROPIC_API_KEY. Set the key, or use "
                       "ANATOMIA_LLM_BACKEND=claude-cli (subscription CLI) / =stub (offline "
                       "tests).");
    auto model =
        resolve_anthropic_model(config.llm_model ? std::string_view{*config.llm_model} : "opus");
    if (!model) return Unexpected{model.error()};
    auto client = create_anthropic_llm(
        {.api_key = *config.anthropic_api_key, .model = *model, .on_usage = usage});
    if (!client) return Unexpected{client.error()};
    return SelectedLlm{std::move(*client), std::move(*model)};
}

ProviderResult<SelectedLlm> select_claude_cli(const ProviderConfig& config,
                                              const UsageHook& usage) {
    std::string model;
    try {
        model = lapilli::one_shot::resolve_model(config.llm_model.value_or("opus"),
                                                 lapilli::one_shot::Provider::claude,
                                                 lapilli::process::current_environment());
    } catch (const lapilli::one_shot::OneShotError& error) {
        return failure(ProviderError::Model, error.what());
    }
    auto client =
        create_claude_cli_llm({.model = model, .bin = config.claude_bin, .on_usage = usage});
    if (!client) return Unexpected{client.error()};
    return SelectedLlm{std::move(*client), std::move(model)};
}

ProviderResult<SelectedLlm> select_llm(LlmBackend backend, const ProviderConfig& config,
                                       const UsageHook& usage) {
    switch (backend) {
        case LlmBackend::Anthropic: return select_anthropic(config, usage);
        case LlmBackend::ClaudeCli: return select_claude_cli(config, usage);
        case LlmBackend::Stub: return SelectedLlm{stub_card, "stub-llm"};
    }
    return failure(ProviderError::Configuration, "unknown LLM backend");
}

std::string describe_llm(LlmBackend backend, const std::string& model) {
    if (backend == LlmBackend::Stub) return "stub-llm";
    return (backend == LlmBackend::Anthropic ? "anthropic(" : "claude-cli(") + model + ")";
}
} // namespace

ProviderResult<ProviderConfig> env_config() {
    const auto env = lapilli::process::current_environment();
    // An empty variable counts as unset.
    const auto read = [&](std::string_view name) {
        auto value = lapilli::process::env_get(env, name);
        if (value && value->empty()) value.reset();
        return value;
    };
    ProviderConfig config;
    const auto backend = parse_backend(read("ANATOMIA_LLM_BACKEND"));
    if (!backend) return Unexpected{backend.error()};
    config.llm_backend = *backend;
    config.anthropic_api_key = read("ANTHROPIC_API_KEY");
    config.llm_model = read("ANATOMIA_LLM_MODEL");
    config.claude_bin = read("ANATOMIA_CLAUDE_BIN");
    config.embed_base_url = read("ANATOMIA_EMBED_BASE_URL");
    config.embed_api_key = read("ANATOMIA_EMBED_API_KEY");
    config.embed_model = read("ANATOMIA_EMBED_MODEL");
    if (const auto raw = read("ANATOMIA_EMBED_DIM")) {
        const auto dim = lapilli::js_math::js_to_number(*raw);
        if (std::isfinite(dim)) config.embed_dim = dim;
    }
    return config;
}

ProviderResult<Providers> resolve_providers(const std::optional<ProviderConfig>& config,
                                            const ProviderHooks& hooks) {
    if (!config) {
        const auto environment = env_config();
        if (!environment) return Unexpected{environment.error()};
        return resolve_providers(*environment, hooks);
    }
    const auto backend = choose_backend(*config);
    auto llm = select_llm(backend, *config, hooks.on_usage);
    if (!llm) return Unexpected{llm.error()};

    Providers result;
    std::string embed_text;
    if (config->embed_base_url && !config->embed_base_url->empty()) {
        result.embed_model_id = config->embed_model.value_or(std::string{kDefaultEmbedModel});
        result.embed = create_open_ai_embedder({.base_url = *config->embed_base_url,
                                                .model = result.embed_model_id,
                                                .api_key = config->embed_api_key});
        embed_text =
            "openai-compat(" + result.embed_model_id + " @ " + *config->embed_base_url + ")";
    } else {
        const auto dim = config->embed_dim.value_or(kDefaultEmbedDim);
        const auto text = lapilli::json::number_to_js_string(dim);
        result.embed = create_hash_embedder(dim);
        result.embed_model_id = "hash-embedder-" + text;
        embed_text = "hash-embedder(dim=" + text + ")";
    }
    auto summary = "llm=" + describe_llm(backend, llm->model_id) + ", embed=" + embed_text;
    result.llm = std::move(llm->client);
    result.llm_model_id = std::move(llm->model_id);
    result.describe = [summary = std::move(summary)] { return summary; };
    return result;
}
} // namespace anatomia::providers
