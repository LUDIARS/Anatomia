// Domain: dynamic-analysis
#pragma once

#include "common/expected.hpp"
#include "dynamic/types.hpp"
#include "dynamic/viz/trace_source.hpp"
#include "integral/scene.hpp"

#include <span>
#include <string_view>
#include <vector>

namespace anatomia::domains {
struct DetectionResult;
struct DomainCard;
} // namespace anatomia::domains

namespace anatomia::dynamic {

// Blank, malformed and unknown-tag lines are skipped, including a truncated final line.
[[nodiscard]] Expected<std::vector<TraceEvent>, TraceError> parse_trace_jsonl(
    std::string_view text) noexcept;
// Project detection results to the domain cards used for stitching.
[[nodiscard]] std::vector<domains::DomainCard> cards_from_domains(
    std::span<const domains::DetectionResult> domains);
// Keep raw active anchors alongside each completed domain-level frame.
[[nodiscard]] std::vector<FrameWithZones> decode_stitched_frames(
    std::span<const TraceEvent> events, std::span<const domains::DomainCard> cards);
// Build a replay source from a recorded stream of runtime events.
[[nodiscard]] RecordedTraceSource trace_source_from_events(
    std::span<const TraceEvent> events, std::span<const domains::DomainCard> cards);
// Construct the scene index directly from the trace file contents.
[[nodiscard]] Expected<integral::SceneModel, TraceError> scene_model_from_trace_file(
    std::string_view jsonl, std::span<const domains::DetectionResult> domains) noexcept;

} // namespace anatomia::dynamic
