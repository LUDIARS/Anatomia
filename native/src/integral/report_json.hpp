#pragma once

#include "common/expected.hpp"
#include "integral/types.hpp"

namespace anatomia::integral {
// The IntegralReport of `integral --json` and POST /api/integral.
[[nodiscard]] Json report_json(const IntegralReport& report);
} // namespace anatomia::integral

namespace anatomia::integral::detail {
// Encode all evidence for callers which retain a judged bundle.
[[nodiscard]] Json result_json(const IntegralResult& result);
// Preserve null answers on recorded judge decisions.
[[nodiscard]] Json decision_json(const ScopeDecision& decision);
// Decode only the decision. The search bundle is always recomputed.
[[nodiscard]] Expected<ScopeDecision, IntegralError> read_decision(const Json& value);
} // namespace anatomia::integral::detail
