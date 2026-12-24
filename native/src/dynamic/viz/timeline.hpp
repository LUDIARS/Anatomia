// Domain: dynamic-analysis
#pragma once

#include "dynamic/stitch.hpp"

#include <optional>
#include <span>
#include <string>
#include <vector>

namespace anatomia::dynamic {

// One domain's duration in a frame of the timeline.
struct TimelineBar {
    std::string domain;
    double duration_us;
};

// An ordered collection of domain bars with frame timing and total duration.
struct TimelineFrame {
    double frame_id;
    double frame_begin_us;
    double frame_end_us;
    std::vector<TimelineBar> bars;
    double total_us;
};

// A window of frames and the domain names needed for its legend.
struct TimelineData {
    std::vector<TimelineFrame> frames;
    std::vector<std::string> domains;
};

// Shape the requested trailing window for the trace timeline.
[[nodiscard]] TimelineData build_timeline(std::span<const StitchedFrame> stitched_frames,
                                          std::optional<double> window = std::nullopt);

} // namespace anatomia::dynamic
