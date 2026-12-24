// Domain: dynamic-analysis
#pragma once

#include "dynamic/stitch.hpp"

#include <optional>
#include <string>
#include <vector>

namespace anatomia::dynamic {

// Pair a domain summary with the raw anchors needed by the graph overlay.
struct FrameWithZones {
    StitchedFrame stitched;
    std::vector<std::string> active_zone_set;
};

// Recorded and live sources share the same ordered window queries. Only the
// live source exposes mutation. No transport or phase classifier is required.
class TraceSource {
public:
    // Read the latest completed frame, if one exists.
    [[nodiscard]] std::optional<StitchedFrame> current_frame() const;
    // Read the latest raw zone anchors, empty before the first frame.
    [[nodiscard]] std::vector<std::string> current_active_zone_set() const;
    // Read at most the requested trailing window in chronological order.
    [[nodiscard]] std::vector<StitchedFrame> recent_frames(double n) const;
    // Indicate whether new frames can arrive on this source.
    [[nodiscard]] bool is_live() const noexcept;

protected:
    explicit TraceSource(std::vector<FrameWithZones> entries, bool live);
    // Keep copies inside the concrete source type so assigning the base cannot change is_live.
    TraceSource(const TraceSource& other) = default;
    TraceSource& operator=(const TraceSource& other) = default;
    TraceSource(TraceSource&& other) noexcept = default;
    TraceSource& operator=(TraceSource&& other) noexcept = default;
    ~TraceSource() = default;
    void append(FrameWithZones entry, double capacity);

private:
    std::vector<FrameWithZones> entries_;
    bool live_;
};

// Fixed recording for replay through the same queries as a live trace.
class RecordedTraceSource final : public TraceSource {
public:
    // Take ownership of the recording in chronological order.
    explicit RecordedTraceSource(std::vector<FrameWithZones> entries);
};

// Mutable trace window bounded by its configured frame capacity.
class LiveTraceSource final : public TraceSource {
public:
    // Start an empty window with the requested capacity.
    explicit LiveTraceSource(double capacity = 512);
    // Append one frame and evict older frames beyond capacity.
    void push(FrameWithZones entry);

private:
    double capacity_;
};

} // namespace anatomia::dynamic
