#include "integral/judge.hpp"

#include "cache/store.hpp"
#include "providers/index.hpp"

#include <lapilli/process.hpp>

#include <utility>

namespace anatomia::integral {

providers::ProviderResult<ProviderJudge> resolve_judge() {
    auto config = providers::env_config();
    if (!config) return Unexpected{config.error()};
    const auto env = lapilli::process::current_environment();
    const auto model =
        lapilli::process::env_get(env, "ANATOMIA_INTEGRAL_JUDGE_MODEL").value_or("");
    config->llm_model = model.empty() ? "sonnet" : model;
    auto resolved = providers::resolve_providers(*config);
    if (!resolved) return Unexpected{resolved.error()};
    ProviderJudge judge;
    judge.failure = std::make_shared<ProviderJudge::Failure>();
    judge.model_id = resolved->llm_model_id;
    judge.cache = cache::resolve_cache_store();
    judge.ask = [llm = std::move(resolved->llm), failure = judge.failure](
                    std::string_view prompt) -> Expected<std::string, IntegralError> {
        auto reply = llm(prompt);
        if (reply) return std::move(*reply);
        failure->message = reply.error().message;
        return Unexpected{IntegralError::Judge};
    };
    return judge;
}

} // namespace anatomia::integral
