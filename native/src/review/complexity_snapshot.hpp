// Domain: supply-verify
#pragma once

#include "common/types.hpp"
#include "review/error.hpp"
#include "supply/metrics.hpp"

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::review {

// Versioned complexity rows with repeated identities retained for matching.
struct FunctionComplexitySnapshot {
    static constexpr int kVersion = 1;
    static constexpr std::string_view kMetric = "call-out-degree-plus-one";
    struct Row {
        std::string key;
        std::optional<std::string> structural_hash;
        std::size_t value = 0;
    };
    // Multiple occurrences of one identity are retained.
    std::vector<Row> functions;
};

// Match graph metrics to functions and derive repository-relative identities.
[[nodiscard]] ReviewResult<FunctionComplexitySnapshot> build_complexity_snapshot(
    std::string_view repo_path, std::span<const FunctionNode> functions,
    std::span<const supply::NodeMetrics> metrics);

} // namespace anatomia::review
