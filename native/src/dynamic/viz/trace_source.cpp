#include "dynamic/viz/trace_source.hpp"

#include "dynamic/viz/window.hpp"

#include <algorithm>
#include <utility>

namespace anatomia::dynamic {
TraceSource::TraceSource(std::vector<FrameWithZones> entries, bool live)
    : entries_(std::move(entries)), live_(live) {}
RecordedTraceSource::RecordedTraceSource(std::vector<FrameWithZones> entries)
    : TraceSource(std::move(entries), false) {}
LiveTraceSource::LiveTraceSource(double capacity) : TraceSource({}, true), capacity_(capacity) {}

std::optional<StitchedFrame> TraceSource::current_frame() const {
    if (entries_.empty()) return std::nullopt;
    return entries_.back().stitched;
}
std::vector<std::string> TraceSource::current_active_zone_set() const {
    if (entries_.empty()) return {};
    return entries_.back().active_zone_set;
}
std::vector<StitchedFrame> TraceSource::recent_frames(double n) const {
    std::vector<StitchedFrame> result;
    const auto start = detail::window_start(entries_.size(), n);
    for (auto index = start; index < entries_.size(); ++index)
        result.push_back(entries_.at(index).stitched);
    return result;
}

bool TraceSource::is_live() const noexcept { return live_; }
void TraceSource::append(FrameWithZones entry, double capacity) {
    entries_.push_back(std::move(entry));
    const auto length = static_cast<double>(entries_.size());
    if (length > capacity) {
        const auto remove = static_cast<std::ptrdiff_t>(std::min(length, length - capacity));
        entries_.erase(entries_.begin(), entries_.begin() + remove);
    }
}
void LiveTraceSource::push(FrameWithZones entry) { append(std::move(entry), capacity_); }
} // namespace anatomia::dynamic
