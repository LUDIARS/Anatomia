#include "dynamic/record/ingest.hpp"

#include "domains/core/card.hpp"
#include "dynamic/event_fields.hpp"
#include "dynamic/protocol.hpp"
#include "dynamic/ringbuffer.hpp"

#include <lapilli/text.hpp>

#include <utility>

namespace anatomia::dynamic {
Expected<std::vector<TraceEvent>, TraceError> parse_trace_jsonl(std::string_view text) noexcept {
    try {
        std::vector<TraceEvent> result;
        while (!text.empty()) {
            const auto end = text.find('\n');
            const auto line = lapilli::text::js_trim(text.substr(0, end));
            if (!line.empty()) {
                auto event = decode_event(std::as_bytes(std::span{line}));
                if (event && detail::fields(*event)) result.push_back(std::move(*event));
            }
            if (end == std::string_view::npos) break;
            text.remove_prefix(end + 1);
        }
        return result;
    } catch (...) {
        return Unexpected{TraceError::Decode};
    }
}
std::vector<domains::DomainCard> cards_from_domains(
    std::span<const domains::DetectionResult> results) {
    std::vector<domains::DomainCard> cards;
    for (const auto& result : results) {
        if (result.role == domains::DomainRole::Policy || result.implementors.empty()) continue;
        domains::DomainCard card;
        card.domain = result.domain;
        card.key_anchors = result.implementors;
        card.cache_key = "detect:" + result.domain;
        cards.push_back(std::move(card));
    }
    return cards;
}

std::vector<FrameWithZones> decode_stitched_frames(std::span<const TraceEvent> events,
                                                   std::span<const domains::DomainCard> cards) {
    std::vector<FrameWithZones> out;
    for (auto& frame : process_events(events)) {
        out.push_back({stitch_frame(frame, cards), std::move(frame.active_zone_set)});
    }
    return out;
}
RecordedTraceSource trace_source_from_events(std::span<const TraceEvent> events,
                                             std::span<const domains::DomainCard> cards) {
    return RecordedTraceSource{decode_stitched_frames(events, cards)};
}
Expected<integral::SceneModel, TraceError> scene_model_from_trace_file(
    std::string_view jsonl, std::span<const domains::DetectionResult> results) noexcept {
    try {
        auto events = parse_trace_jsonl(jsonl);
        if (!events) return Unexpected{events.error()};
        return integral::scene_model_from_trace(
            trace_source_from_events(*events, cards_from_domains(results)));
    } catch (...) {
        return Unexpected{TraceError::Decode};
    }
}
} // namespace anatomia::dynamic
