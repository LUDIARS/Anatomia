#pragma once

#include "supply/landing.hpp"

#include <string>
#include <string_view>
#include <vector>

namespace anatomia::core {
struct AnalysisContext;
} // namespace anatomia::core

namespace anatomia::supply {

// Task affinity for a single candidate domain.
struct DomainScore {
    std::string name;
    double score = 0;
};

// Domain, layer and sibling lookups backed by the same analysis.
struct LandingInjections {
    DomainDetector detector;
    LayerRules layer_rules;
    SiblingLookup siblings;
};

// Rank the known domains against the task description.
[[nodiscard]] std::vector<DomainScore> score_domains(const core::AnalysisContext& ctx,
                                                     std::string_view task);

// These callbacks borrow ctx. The caller keeps the analysis alive through the last invocation.
[[nodiscard]] DomainDetector context_domain_detector(const core::AnalysisContext& ctx);
// Bind sibling selection to the borrowed analysis.
[[nodiscard]] SiblingLookup context_sibling_lookup(const core::AnalysisContext& ctx);
// Expose the analysis's layer assignments to the landing step.
[[nodiscard]] LayerRules context_layer_rules(const core::AnalysisContext& ctx);
// Bind all three lookups for as long as the caller retains the analysis.
[[nodiscard]] LandingInjections landing_injections(const core::AnalysisContext& ctx);
// Resolve a task with those lookups.
[[nodiscard]] SupplyResult<std::vector<Landing>> landings_for_task(const core::AnalysisContext& ctx,
                                                                   const LandingTask& task);

} // namespace anatomia::supply
