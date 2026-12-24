// Domain: supply-verify
#pragma once

#include "common/types.hpp"
#include "providers/types.hpp"
#include "supply/error.hpp"
#include "supply/plan/types.hpp"

#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace anatomia::cache {
class ICacheStore;
} // namespace anatomia::cache

namespace anatomia::core {

struct AnalysisContext;

// Borrow the providers, card store and plan for the diff. The cached embedder retains its store.
struct VerifyOptions {
    const providers::Providers* providers = nullptr;
    cache::ICacheStore* card_cache = nullptr;
    std::shared_ptr<cache::ICacheStore> embedding_cache{};
    const supply::Plan* plan = nullptr;
    std::optional<std::string> plan_repo{};
};

// Evaluate a diff in the current analysis, optionally restricting its target path.
[[nodiscard]] supply::SupplyResult<Verdict> build_verdict(
    const AnalysisContext& ctx, std::string_view diff,
    std::optional<std::string_view> target_path = std::nullopt,
    const VerifyOptions& opts = VerifyOptions{});

} // namespace anatomia::core
