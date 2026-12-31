// @spec verify — 5 ゲート検証パイプライン
#include "supply/verify_session.hpp"

#include "cache/instrumented.hpp"
#include "cache/session_context.hpp"
#include "cache/store.hpp"
#include "cache/transcript.hpp"
#include "providers/index.hpp"

#include <chrono>
#include <exception>
#include <utility>

namespace anatomia::supply {
namespace {
double now_ms() {
    const auto now = std::chrono::system_clock::now().time_since_epoch();
    return static_cast<double>(std::chrono::duration_cast<std::chrono::milliseconds>(now).count());
}
} // namespace

SupplyResult<std::shared_ptr<const VerifySession>> resolve_verify_session() {
    try {
        const auto log = cache::resolve_transcript();
        const auto session = [fallback = log.session] {
            return cache::current_session().value_or(fallback);
        };
        // The hook needs the model that is only known once the clients exist.
        const auto model = std::make_shared<std::string>();
        auto resolved = providers::resolve_providers(
            std::nullopt, {.on_usage = [transcript = log.transcript, session,
                                        model](const cache::LlmUsage& usage) {
                transcript->record({{"kind", "llm"},
                                    {"ts", now_ms()},
                                    {"session", session()},
                                    {"model", *model},
                                    {"usage",
                                     {{"inputTokens", usage.input_tokens},
                                      {"outputTokens", usage.output_tokens},
                                      {"cacheReadTokens", usage.cache_read_tokens},
                                      {"cacheCreationTokens", usage.cache_creation_tokens}}}});
            }});
        if (!resolved)
            return Unexpected{SupplyFailure{SupplyError::Provider, resolved.error().message}};
        *model = resolved->llm_model_id;
        auto cards = cache::resolve_cache_store();
        if (log.enabled)
            cards = cache::instrument_store(std::move(cards), {.ns = "card",
                                                               .transcript = log.transcript,
                                                               .session = session,
                                                               .model = *model,
                                                               .counters = nullptr})
                        .store;
        return std::make_shared<const VerifySession>(
            VerifySession{.providers = std::move(*resolved),
                          .card_cache = std::move(cards),
                          .measured = log.enabled,
                          .session = log.session});
    } catch (const std::exception& error) {
        return Unexpected{SupplyFailure{SupplyError::Cache, error.what()}};
    }
}

SupplyResult<std::shared_ptr<const VerifySession>> shared_verify_session() {
    static const auto shared = resolve_verify_session();
    return shared;
}
} // namespace anatomia::supply
