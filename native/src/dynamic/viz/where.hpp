// Domain: dynamic-analysis
#pragma once

#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace anatomia::domains {
struct DomainCard;
} // namespace anatomia::domains

namespace anatomia::dynamic {

// Current location with optional domain, function anchor and phase.
struct WhereLabel {
    double frame_id;
    std::optional<std::string> domain;
    std::optional<std::string> function_anchor_id;
    std::string label;
    std::optional<std::string> phase;
};

// Resolve active anchors to a location label for the current frame.
[[nodiscard]] WhereLabel build_where(double frame_id, std::span<const std::string> active_zones,
                                     std::span<const domains::DomainCard> cards,
                                     std::optional<std::string_view> phase = std::nullopt);

} // namespace anatomia::dynamic
