// Domain: dynamic-analysis
#pragma once

#include "dynamic/types.hpp"

#include <lapilli/ordered.hpp>

#include <optional>
#include <span>
#include <string>
#include <vector>

namespace anatomia::dynamic {

// Retain a partial frame and its open zones across event batches.
struct RingBufferState {
    struct ZoneStackEntry {
        std::string anchor_id;
        double enter_ts;
    };
    struct InProgressFrame {
        double frame_id;
        double frame_begin_us;
        std::vector<ZoneStackEntry> zone_stack;
        lapilli::OrderedMap<std::string, double> zone_times;
        lapilli::OrderedSet<std::string> active_zone_set;
    };

    std::optional<InProgressFrame> current_frame;
};

// Start a stream without an active frame.
[[nodiscard]] RingBufferState create_ring_buffer_state();
// Optional streaming state is borrowed and updated in place. Its owner retains it between calls.
[[nodiscard]] std::vector<DecodedFrame> process_events(std::span<const TraceEvent> events,
                                                       RingBufferState* state = nullptr);

} // namespace anatomia::dynamic
