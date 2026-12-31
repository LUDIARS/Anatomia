#pragma once

#include "domains/focused_testing/focused_testing.hpp"

#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::web {

// Tells Augur why the request was widened.
inline constexpr std::string_view kUxCriticalConstraint =
    "UX-critical domains are mandatory: test suggestions must cover them (Anatomia A-10).";

// The caller's policies widened by the mandatory domains. No policies means nothing to focus on.
struct UxCriticalPolicies {
    std::optional<std::vector<domains::focused_testing::DomainFocusPolicy>> policies;
    std::vector<std::string> added;
    std::vector<std::string> raised;
};

// A listed domain keeps the caller's patterns and becomes critical. A domain the analysis does
// not know is skipped, because the mandatory policy must not refuse a valid request.
[[nodiscard]] UxCriticalPolicies with_ux_critical_policies(
    std::optional<std::vector<domains::focused_testing::DomainFocusPolicy>> requested,
    std::span<const std::string> ux_critical_domains, std::span<const std::string> analyzed);

} // namespace anatomia::web
