// Domain: integral-search
#pragma once

#include "common/expected.hpp"
#include "integral/agent.hpp"
#include "integral/cache.hpp"
#include "integral/scene.hpp"
#include "integral/search.hpp"
#include "integral/types.hpp"

#include <optional>
#include <string>

namespace anatomia::integral {

// Optional inputs are borrowed for the duration of run_integral. Without an
// injected judge the result is deterministic and no path-cache entry is consulted.
struct RunIntegralOptions {
    const SceneModel* scenes = nullptr;
    ScopeJudge llm;
    std::optional<std::string> model_id;
    std::optional<std::string> fingerprint;
    IntegralCache* cache = nullptr;
    const modules::ModuleEvaluation* module_eval = nullptr;
};

// Run the search and optionally reuse or request a scope decision.
[[nodiscard]] Expected<IntegralReport, IntegralError> run_integral(
    const IntegralContext& ctx, const IntegralQuery& query,
    const RunIntegralOptions& opts = RunIntegralOptions{});

} // namespace anatomia::integral
