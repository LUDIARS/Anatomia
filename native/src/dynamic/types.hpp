// Domain: dynamic-analysis
#pragma once

#include "common/expected.hpp"
#include "common/types.hpp"

#include <lapilli/ordered.hpp>

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace anatomia::dynamic {

enum class TraceError : std::uint8_t { RuntimeFile, Encode, Decode, Digest };
// Return a stable diagnostic label for a trace failure.
[[nodiscard]] std::string_view to_string(TraceError error) noexcept;

enum class TraceEventType { FrameBegin, FrameEnd, ZoneEnter, ZoneExit };

// Preserve JS numbers, including fractional times. The event alternative determines
// the JSON "type" tag. Zone anchorId is a raw runtime string, not a resolved CodeNode.
struct FrameBeginEvent {
    static constexpr auto kType = TraceEventType::FrameBegin;
    double frame_id;
    double timestamp_us;
};
// Close the runtime frame with the matching numeric identifier.
struct FrameEndEvent {
    static constexpr auto kType = TraceEventType::FrameEnd;
    double frame_id;
    double timestamp_us;
};
// Open a timed zone using the raw runtime anchor.
struct ZoneEnterEvent {
    static constexpr auto kType = TraceEventType::ZoneEnter;
    std::string anchor_id;
    double timestamp_us;
};
// Close a timed zone at the recorded microsecond timestamp.
struct ZoneExitEvent {
    static constexpr auto kType = TraceEventType::ZoneExit;
    std::string anchor_id;
    double timestamp_us;
};

// decodeEvent accepts any JSON value. Keep noncanonical objects intact when a
// typed alternative would discard fields or change the original property order.
using TraceEvent =
    std::variant<FrameBeginEvent, FrameEndEvent, ZoneEnterEvent, ZoneExitEvent, Json>;

// A completed frame before domain lookup, with accumulated time per anchor.
struct DecodedFrame {
    double frame_id;
    double frame_begin_us;
    double frame_end_us;
    std::vector<std::string> active_zone_set;
    lapilli::OrderedMap<std::string, double> zone_times;
};

// Callers can type-check the two wire operations before their implementation is linked.
// The named functions and their input tests belong to the trace implementation.
using EncodeEvent = Expected<std::vector<std::byte>, TraceError>(const TraceEvent&) noexcept;
using DecodeEvent = Expected<TraceEvent, TraceError>(std::span<const std::byte>) noexcept;

} // namespace anatomia::dynamic
