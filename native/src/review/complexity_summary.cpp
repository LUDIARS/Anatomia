// @spec feature: PR 差分の一時レビュー（ephemeral PR diff review）
#include "review/pr_diff.hpp"

#include <lapilli/js_math.hpp>

#include <algorithm>

namespace anatomia::review {

PrComplexitySummary summarize_complexity(std::span<const double> cyclomatic) {
    if (cyclomatic.empty()) return {.score = 100};
    double total = 0;
    double maximum = 0;
    for (const auto value : cyclomatic) {
        total += value;
        maximum = std::max(maximum, value);
    }
    const auto average = total / static_cast<double>(cyclomatic.size());
    // An average of 1 scores 100 and an average of 5 scores 50.
    const auto score = lapilli::js_math::js_round(100 / (1 + std::max(0.0, average - 1) / 4));
    return {.functions = cyclomatic.size(),
            .average_cyclomatic =
                lapilli::js_math::js_to_number(lapilli::js_math::js_to_fixed(average, 3)),
            .maximum_cyclomatic = maximum,
            .score = std::clamp(score, 0.0, 100.0)};
}

} // namespace anatomia::review
