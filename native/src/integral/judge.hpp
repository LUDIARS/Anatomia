#pragma once

#include "integral/agent.hpp"
#include "integral/cache.hpp"
#include "providers/error.hpp"

#include <memory>
#include <optional>
#include <string>

namespace anatomia::integral {

// The scope judge selected by the environment, with the store for its decisions.
struct ProviderJudge {
    // Why the last request failed. IntegralError::Judge has no room for the provider's message.
    struct Failure {
        std::optional<std::string> message;
    };

    ScopeJudge ask;
    std::string model_id;
    std::shared_ptr<IntegralCache> cache;
    std::shared_ptr<Failure> failure;
};

// Resolve the judge model from ANATOMIA_INTEGRAL_JUDGE_MODEL, which defaults to Sonnet, and
// everything else from the variables of the other providers.
[[nodiscard]] providers::ProviderResult<ProviderJudge> resolve_judge();

} // namespace anatomia::integral
