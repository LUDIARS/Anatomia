#include "dynamic/ringbuffer.hpp"

#include "dynamic/event_fields.hpp"

#include <algorithm>
#include <iterator>
#include <utility>

namespace anatomia::dynamic {
namespace {
using Frame = RingBufferState::InProgressFrame;

void accumulate(Frame& frame, const std::string& anchor, double delta) {
    frame.zone_times.set(anchor, frame.zone_times.get_copy(anchor).value_or(0) + delta);
}

void close_zone(Frame& frame, const detail::EventFields& event) {
    auto& stack = frame.zone_stack;
    const auto it = std::find_if(stack.rbegin(), stack.rend(),
                                 [&](const auto& zone) { return zone.anchor_id == event.anchor; });
    if (it == stack.rend()) return;
    accumulate(frame, event.anchor, event.time - it->enter_ts);
    stack.erase(std::prev(it.base()));
}
} // namespace

RingBufferState create_ring_buffer_state() { return {}; }

std::vector<DecodedFrame> process_events(std::span<const TraceEvent> events,
                                         RingBufferState* state) {
    auto local = create_ring_buffer_state();
    auto& current = (state ? *state : local).current_frame;
    std::vector<DecodedFrame> completed;
    for (const auto& item : events) {
        const auto event = detail::fields(item);
        if (!event) continue;
        if (event->type == TraceEventType::FrameBegin) {
            current = Frame{event->frame, event->time, {}, {}, {}};
            continue;
        }
        if (!current) continue;
        if (event->type == TraceEventType::ZoneEnter) {
            current->zone_stack.push_back({event->anchor, event->time});
            current->active_zone_set.add(event->anchor);
        } else if (event->type == TraceEventType::ZoneExit) {
            close_zone(*current, *event);
        } else {
            for (const auto& entry : current->zone_stack) {
                accumulate(*current, entry.anchor_id, event->time - entry.enter_ts);
            }
            completed.push_back({current->frame_id, current->frame_begin_us, event->time,
                                 current->active_zone_set.values(),
                                 std::move(current->zone_times)});
            current.reset();
        }
    }
    return completed;
}
} // namespace anatomia::dynamic
