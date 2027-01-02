#pragma once

#include "common/types.hpp"
#include "domains/focused_testing/focused_testing.hpp"

#include <array>
#include <string_view>

namespace anatomia::domains::focused_testing {

// JSON names in enum order.
inline constexpr std::array<std::string_view, 4> kPriorityNames{"critical", "high", "medium",
                                                                "low"};
inline constexpr std::array<std::string_view, 6> kRiskNames{
    "boundary", "memory_safety", "authorization", "state_transition", "concurrency", "contract"};

// The record Node hands to Augur, with keys in the same order.
[[nodiscard]] Json to_json(const FocusedTestingFacts& facts);

} // namespace anatomia::domains::focused_testing
