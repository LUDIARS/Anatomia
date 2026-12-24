// Domain: dynamic-analysis
#include "domains/core/detect.hpp"
#include "dynamic/inject_cpp.hpp"
#include "dynamic/inject_csharp.hpp"
#include "dynamic/phase/signature.hpp"
#include "dynamic/record/ingest.hpp"
#include "dynamic/ringbuffer.hpp"
#include "dynamic/stitch.hpp"
#include "dynamic/types.hpp"
#include "dynamic/viz/active.hpp"
#include "dynamic/viz/timeline.hpp"
#include "dynamic/viz/trace_source.hpp"
#include "dynamic/viz/where.hpp"

#include <lapilli/test/check.hpp>

#include <type_traits>
#include <utility>

namespace anatomia::dynamic {

static_assert(std::is_same_v<decltype(&generate_cpp_patches), decltype(&generate_c_sharp_patches)>);
static_assert(std::is_same_v<decltype(&generate_cpp_header), decltype(&generate_c_sharp_stub)>);
static_assert(
    std::is_same_v<decltype(std::declval<DecodeEvent&>()({})), Expected<TraceEvent, TraceError>>);
static_assert(noexcept(std::declval<DecodeEvent&>()({})));
static_assert(
    std::is_same_v<decltype(std::declval<EncodeEvent&>()(std::declval<const TraceEvent&>())),
                   Expected<std::vector<std::byte>, TraceError>>);
static_assert(std::is_nothrow_invocable_v<EncodeEvent&, const TraceEvent&>);
static_assert(std::is_same_v<decltype(process_events(std::declval<std::vector<TraceEvent>&>())),
                             std::vector<DecodedFrame>>);
static_assert(std::is_same_v<decltype(decode_stitched_frames),
                             std::vector<FrameWithZones>(std::span<const TraceEvent>,
                                                         std::span<const domains::DomainCard>)>);
static_assert(std::is_same_v<decltype(trace_source_from_events),
                             RecordedTraceSource(std::span<const TraceEvent>,
                                                 std::span<const domains::DomainCard>)>);
static_assert(
    std::is_same_v<decltype(integral::scene_model_from_trace),
                   Expected<integral::SceneModel, TraceError>(const TraceSource&, double)>);
static_assert(
    std::is_same_v<decltype(scene_model_from_trace_file),
                   Expected<integral::SceneModel, TraceError>(
                       std::string_view, std::span<const domains::DetectionResult>) noexcept>);
static_assert(noexcept(parse_trace_jsonl("")));
static_assert(noexcept(scene_model_from_trace_file("", {})));
static_assert(std::is_same_v<decltype(scene_model_from_trace_file("", {})),
                             Expected<integral::SceneModel, TraceError>>);
static_assert(!std::is_assignable_v<TraceSource&, const LiveTraceSource&>);
static_assert(!std::is_assignable_v<TraceSource&, RecordedTraceSource&&>);
static_assert(std::is_nothrow_move_constructible_v<RecordedTraceSource>);
static_assert(std::is_nothrow_move_constructible_v<LiveTraceSource>);
static_assert(std::is_same_v<decltype(RecordedTraceSource({}).current_frame()),
                             std::optional<StitchedFrame>>);
static_assert(
    std::is_same_v<decltype(LiveTraceSource().recent_frames(1)), std::vector<StitchedFrame>>);

constexpr auto kTraceEvents =
    "trace events retain all four tags, raw zone IDs and fractional timestamps";
LAPILLI_TEST(kTraceEvents) {
    const std::vector<TraceEvent> events{
        FrameBeginEvent{.frame_id = 17, .timestamp_us = 1.25},
        ZoneEnterEvent{.anchor_id = "0001", .timestamp_us = 2.25},
        ZoneExitEvent{.anchor_id = "0001", .timestamp_us = 3.5},
        FrameEndEvent{.frame_id = 17, .timestamp_us = 4.75},
    };
    LAPILLI_CHECK_EQ(std::get<FrameBeginEvent>(events.front()).frame_id, 17);
    LAPILLI_CHECK_EQ(std::get<ZoneEnterEvent>(events.at(1)).anchor_id, "0001");
    LAPILLI_CHECK_EQ(std::get<ZoneExitEvent>(events.at(2)).timestamp_us, 3.5);
    LAPILLI_CHECK_EQ(std::get<FrameEndEvent>(events.back()).timestamp_us, 4.75);
    const RingBufferState state;
    LAPILLI_CHECK(!state.current_frame.has_value());
}

constexpr auto kFrameCopy =
    "a copied trace frame retains activation order separately from duration totals";
LAPILLI_TEST(kFrameCopy) {
    FrameWithZones frame{};
    frame.active_zone_set = {"0001", "0002"};
    frame.stitched.domain_times.set("z", 4.25);
    frame.stitched.domain_times.set("a", 7.5);
    const auto copy = frame;
    frame.stitched.domain_times.clear();
    LAPILLI_CHECK_EQ(copy.active_zone_set.front(), "0001");
    LAPILLI_CHECK_EQ(copy.stitched.domain_times.begin()->first, "z");
    LAPILLI_CHECK_EQ(copy.stitched.domain_times.get_copy("a"), 7.5);
    LAPILLI_CHECK(!copy.stitched.hot_zone.has_value());
}

} // namespace anatomia::dynamic
