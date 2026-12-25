#pragma once
#include "core/analyze.hpp"

namespace anatomia::tests::core {
// Reproduce scripts/native/analysis.mjs contextJson, including every nested Map and Set.
[[nodiscard]] Json serialize(const anatomia::core::AnalysisContext& context);
} // namespace anatomia::tests::core
