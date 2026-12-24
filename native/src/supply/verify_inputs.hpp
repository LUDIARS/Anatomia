// Domain: supply-verify
#pragma once

#include "common/types.hpp"
#include "supply/error.hpp"
#include "supply/metrics.hpp"
#include "supply/thresholds.hpp"

#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace anatomia::core {
struct AnalysisContext;
} // namespace anatomia::core

namespace anatomia::supply {

// Collect each domain's anchors in analysis order.
[[nodiscard]] DomainMembership membership_of(const core::AnalysisContext& ctx);
// Derive verification cutoffs from the repository graph and its ownership data.
[[nodiscard]] SupplyResult<Thresholds> verify_thresholds(const core::AnalysisContext& ctx);
// Select comparison functions for the target path and changed functions.
[[nodiscard]] std::vector<FunctionNode> select_siblings(const core::AnalysisContext& ctx,
                                                        std::optional<std::string_view> target_path,
                                                        std::span<const FunctionNode> changed);

} // namespace anatomia::supply
