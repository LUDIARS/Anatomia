// Domain: dynamic-analysis
#pragma once

#include "dynamic/types.hpp"

#include <lapilli/ordered.hpp>

#include <optional>
#include <span>
#include <string>
#include <vector>

namespace anatomia::domains {
struct DomainCard;
} // namespace anatomia::domains

namespace anatomia::dynamic {

// The anchor with the highest accumulated zone time and its domain.
struct HotZone {
    std::string anchor_id;
    std::string domain;
    double accumulated_us;
};

// Domain-level timing and activity for one decoded frame.
struct StitchedFrame {
    double frame_id;
    double frame_begin_us;
    double frame_end_us;
    std::vector<std::string> active_domains;
    std::optional<HotZone> hot_zone;
    lapilli::OrderedMap<std::string, double> domain_times;
};

// Resolve active anchors through domain cards and aggregate their durations.
[[nodiscard]] StitchedFrame stitch_frame(const DecodedFrame& frame,
                                         std::span<const domains::DomainCard> cards);

} // namespace anatomia::dynamic
