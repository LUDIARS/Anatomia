// Domain: supply-verify
#pragma once

#include "common/types.hpp"
#include "supply/cache.hpp"
#include "supply/error.hpp"
#include "supply/landing.hpp"

#include <optional>
#include <string>
#include <vector>

namespace anatomia::core {

struct AnalysisContext;
using supply::Landing;
using supply::LandingTask;

// Task, optional domain hints and selection limits for one context request.
struct BundleRequest {
    std::string task;
    std::optional<std::vector<std::string>> domain_hints;
    std::optional<double> top_clauses;
    std::optional<double> top_exemplars;
    std::optional<double> max_bundle_bytes;
};

// ctx and an explicitly supplied cache are borrowed from the caller during assembly.
// Omission selects the process-shared bundle cache.
[[nodiscard]] supply::SupplyResult<ContextBundle> build_context_bundle(
    const AnalysisContext& ctx, const BundleRequest& req,
    supply::BundleCache* bundle_cache = nullptr);

} // namespace anatomia::core
