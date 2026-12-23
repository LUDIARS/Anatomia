#pragma once

#include "common/types.hpp"
#include "providers/types.hpp"
#include "supply/cache.hpp"
#include "supply/error.hpp"
#include "supply/plan/types.hpp"

#include <optional>
#include <string>
#include <string_view>

namespace anatomia::cache {
struct CachedVector;
} // namespace anatomia::cache

namespace anatomia::domains {
struct DomainCard;
} // namespace anatomia::domains

namespace anatomia::core {

struct AnalysisContext;

// All injected dependencies are borrowed from the caller for the entire diff.
struct VerifyOptions {
    const providers::Providers* providers = nullptr;
    cache::CacheStore<domains::DomainCard>* card_cache = nullptr;
    cache::CacheStore<cache::CachedVector>* embedding_cache = nullptr;
    const supply::plan::Plan* plan = nullptr;
    std::optional<std::string> plan_repo;
};

// Evaluate a diff in the current analysis, optionally restricting its target path.
[[nodiscard]] supply::SupplyResult<Verdict> build_verdict(
    const AnalysisContext& ctx, std::string_view diff,
    std::optional<std::string_view> target_path = std::nullopt,
    const VerifyOptions& opts = VerifyOptions{});

} // namespace anatomia::core
