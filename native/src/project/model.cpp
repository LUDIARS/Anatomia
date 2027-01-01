// @spec domains サブコマンド
#include "project/model.hpp"

#include "cache/session_context.hpp"
#include "cache/store.hpp"

#include <chrono>
#include <memory>
#include <utility>

namespace anatomia::project::detail {
namespace {
void record(const std::string& model, const cache::LlmUsage& usage) {
    const auto& observer = measurement();
    const auto now = std::chrono::system_clock::now().time_since_epoch();
    observer.transcript->record(
        {{"kind", "llm"},
         {"ts", std::chrono::duration_cast<std::chrono::milliseconds>(now).count()},
         {"session", cache::current_session().value_or(observer.session)},
         {"model", model},
         {"usage",
          {{"inputTokens", usage.input_tokens},
           {"outputTokens", usage.output_tokens},
           {"cacheReadTokens", usage.cache_read_tokens},
           {"cacheCreationTokens", usage.cache_creation_tokens}}}});
}
} // namespace

const cache::ResolvedTranscript& measurement() {
    static const auto observer = cache::resolve_transcript();
    return observer;
}

providers::ProviderResult<providers::Providers> measured_providers() {
    // The identity is known only once the client exists, which is before its first call.
    const auto id = std::make_shared<std::string>();
    providers::ProviderHooks hooks;
    hooks.on_usage = [id](const cache::LlmUsage& usage) { record(*id, usage); };
    auto resolved = providers::resolve_providers(std::nullopt, hooks);
    if (resolved) *id = resolved->llm_model_id;
    return resolved;
}

std::function<Expected<std::string, domains::DomainDiagnostic>(std::string_view)> completion(
    providers::LLMClient llm) {
    return [llm = std::move(llm)](
               std::string_view prompt) -> Expected<std::string, domains::DomainDiagnostic> {
        auto text = llm(prompt);
        if (!text)
            return Unexpected{domains::DomainDiagnostic{domains::DomainError::CompletionFailed,
                                                        text.error().message}};
        return std::move(*text);
    };
}

domains::AuthoringResult<domains::DraftModel> draft_model(bool measured) {
    auto resolved = measured ? measured_providers() : providers::resolve_providers();
    if (!resolved)
        return Unexpected{
            domains::AuthoringFailure{domains::AuthoringError::Model, resolved.error().message}};
    return domains::DraftModel{completion(std::move(resolved->llm)), resolved->llm_model_id,
                               cache::resolve_cache_store()};
}
} // namespace anatomia::project::detail
