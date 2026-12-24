#include "context/load_context.hpp"
#include "domains/core/card.hpp"
#include "dynamic/phase/signature.hpp"
#include "dynamic/protocol.hpp"
#include "dynamic/record/ingest.hpp"
#include "dynamic/ringbuffer.hpp"
#include "dynamic/viz/active.hpp"
#include "dynamic/viz/timeline.hpp"
#include "dynamic/viz/where.hpp"

#include <lapilli/test/check.hpp>

#include <bit>
#include <fstream>
#include <iterator>

namespace anatomia::dynamic {
namespace {

Json nullable(const std::optional<std::string>& value) {
    return value ? Json(*value) : Json(nullptr);
}

Json times(const lapilli::OrderedMap<std::string, double>& values) {
    auto out = Json::object();
    for (const auto& [key, value] : values) out[key] = value;
    return out;
}

Json summary(const StitchedFrame& frame) {
    Json hot = nullptr;
    if (frame.hot_zone) {
        const auto& item = *frame.hot_zone;
        hot = {{"anchorId", item.anchor_id},
               {"domain", item.domain},
               {"accumulatedUs", item.accumulated_us}};
    }
    return {{"frameId", frame.frame_id},
            {"frameBeginUs", frame.frame_begin_us},
            {"frameEndUs", frame.frame_end_us},
            {"activeDomains", frame.active_domains},
            {"hotZone", hot},
            {"domainTimes", times(frame.domain_times)}};
}

Json timeline(const TimelineData& data) {
    auto frames = Json::array();
    for (const auto& item : data.frames) {
        auto bars = Json::array();
        for (const auto& bar : item.bars)
            bars.push_back({{"domain", bar.domain}, {"durationUs", bar.duration_us}});
        frames.push_back({{"frameId", item.frame_id},
                          {"frameBeginUs", item.frame_begin_us},
                          {"frameEndUs", item.frame_end_us},
                          {"bars", bars},
                          {"totalUs", item.total_us}});
    }
    return {{"frames", frames}, {"domains", data.domains}};
}
Json signature(const StitchedFrame& frame, const SignatureOptions& options = SignatureOptions{}) {
    const auto result = frame_signature(frame, options);
    LAPILLI_CHECK(result);
    return {{"id", result->id},
            {"domains", result->domains},
            {"hotDomain", nullable(result->hot_domain)}};
}

void check_events(std::span<const TraceEvent> events, const Json& expected) {
    LAPILLI_CHECK_EQ(events.size(), expected.at("events").size());
    RingBufferState state = create_ring_buffer_state();
    auto decoded = Json::array();
    for (std::size_t index = 0; index < events.size(); ++index) {
        const auto bytes = encode_event(events[index]);
        LAPILLI_CHECK(bytes);
        std::string text;
        for (const auto byte : *bytes) text.push_back(std::bit_cast<char>(byte));
        LAPILLI_CHECK_EQ(text, lapilli::json::stringify(expected.at("events").at(index)));
        for (const auto& frame : process_events(events.subspan(index, 1), &state)) {
            decoded.push_back({{"frameId", frame.frame_id},
                               {"frameBeginUs", frame.frame_begin_us},
                               {"frameEndUs", frame.frame_end_us},
                               {"activeZoneSet", frame.active_zone_set},
                               {"zoneTimes", times(frame.zone_times)}});
        }
    }
    LAPILLI_CHECK(!state.current_frame);
    LAPILLI_CHECK(decoded == expected.at("decoded"));
}

void check_scene(const integral::SceneModel& model, const Json& expected) {
    auto scenes = Json::array();
    for (const auto& scene : model.scenes()) {
        Json item = {{"id", scene.id}};
        if (scene.label) item["label"] = *scene.label;
        item["domains"] = scene.domains;
        scenes.push_back(std::move(item));
        LAPILLI_CHECK(model.scene_by_id(scene.id) == &scene);
        for (const auto& domain : scene.domains)
            LAPILLI_CHECK(!model.scenes_for_domain(domain).empty());
    }
    LAPILLI_CHECK(scenes == expected);
    LAPILLI_CHECK(model.scene_by_id("not a scene") == nullptr);
}

void check_viz(const Json& expected, const std::vector<FrameWithZones>& replay,
               const std::vector<domains::DomainCard>& cards, const std::vector<CodeNode>& nodes) {
    LiveTraceSource live(2);
    LAPILLI_CHECK(live.is_live() && !live.current_frame());
    for (std::size_t i = 0; i < replay.size(); ++i) {
        const auto& entry = replay.at(i);
        live.push(entry);
        const auto& frame = entry.stitched;
        const auto& active = entry.active_zone_set;
        const Json item = {{"stitched", summary(frame)}, {"activeZoneSet", active}};
        LAPILLI_CHECK(item == expected.at("replay").at(i));
        LAPILLI_CHECK(signature(frame) == expected.at("signatures").at(i));
        LAPILLI_CHECK(signature(frame, {1, false}) == expected.at("limited").at(i));
        const auto overlay = build_active_overlay(active, nodes);
        const Json groups = {{"litAnchors", overlay.lit_anchors},
                             {"dimAnchors", overlay.dim_anchors},
                             {"litCount", overlay.lit_count},
                             {"totalCount", overlay.total_count}};
        LAPILLI_CHECK(groups == expected.at("overlays").at(i));
        const auto where = build_where(frame.frame_id, active, cards, "phase:🚀1234567890");
        const Json label = {{"frameId", where.frame_id},
                            {"domain", nullable(where.domain)},
                            {"functionAnchorId", nullable(where.function_anchor_id)},
                            {"label", where.label},
                            {"phase", nullable(where.phase)}};
        LAPILLI_CHECK(label == expected.at("cursors").at(i));
        LAPILLI_CHECK(live.current_active_zone_set() == active);
    }
    LAPILLI_CHECK_EQ(live.recent_frames(10).size(), 2U);
    LAPILLI_CHECK(timeline(build_timeline(live.recent_frames(0))) == expected.at("recent"));
}

void check_record(const std::string& project) {
    std::ifstream file("07/trace-" + project + ".json", std::ios::binary);
    LAPILLI_CHECK(file.is_open());
    const auto expected =
        lapilli::json::parse(std::string{std::istreambuf_iterator<char>{file}, {}});
    const auto ctx = tests::context::load_context("context/" + project + ".json");
    LAPILLI_CHECK(ctx);
    auto results = ctx->domains.value_or(std::vector<domains::DetectionResult>{});
    std::vector<CodeNode> nodes;
    for (const auto& [key, node] : ctx->graph.raw().nodes) nodes.push_back(node);
    domains::DetectionResult policy;
    policy.domain = "policy";
    policy.role = domains::DomainRole::Policy;
    policy.implementors.push_back(nodes.at(0).id);
    results.push_back(policy);
    domains::DetectionResult legacy;
    legacy.domain = "試験";
    legacy.implementors.push_back(nodes.at(1).id);
    results.push_back(legacy);
    results.emplace_back();
    const auto cards = cards_from_domains(results);
    auto list = Json::array();
    for (const auto& card : cards) {
        std::vector<std::string> anchors;
        for (const auto& id : card.key_anchors) anchors.push_back(id.value);
        LAPILLI_CHECK(card.complexity == domains::DomainCard::Complexity::Medium);
        list.push_back({{"domain", card.domain},
                        {"summary", card.summary},
                        {"rules", card.rules},
                        {"keyAnchors", anchors},
                        {"specRefs", card.spec_refs},
                        {"complexity", "medium"},
                        {"cacheKey", card.cache_key}});
    }
    LAPILLI_CHECK(list == expected.at("cards"));
    const auto text = expected.at("text").get<std::string>();
    const auto events = parse_trace_jsonl(text);
    LAPILLI_CHECK(events);
    check_events(*events, expected);
    const auto replay = decode_stitched_frames(*events, cards);
    LAPILLI_CHECK_EQ(replay.size(), expected.at("replay").size());
    check_viz(expected, replay, cards, nodes);
    const auto recorded = trace_source_from_events(*events, cards);
    LAPILLI_CHECK(!recorded.is_live() && recorded.current_frame());
    const auto frames = recorded.recent_frames(0);
    LAPILLI_CHECK(timeline(build_timeline(frames)) == expected.at("timeline"));
    LAPILLI_CHECK(timeline(build_timeline(frames, 2)) == expected.at("recent"));
    LAPILLI_CHECK_EQ(domain_set_jaccard(frames.at(0).active_domains, frames.at(1).active_domains),
                     expected.at("overlap").get<double>());
    const auto scenes = scene_model_from_trace_file(text, results);
    LAPILLI_CHECK(scenes);
    check_scene(*scenes, expected.at("scenes"));
}
constexpr auto kIngest = "recording to scenes in normal and recovered Node contexts";
LAPILLI_TEST(kIngest) {
    check_record("market");
    check_record("recovery");
    const auto empty = scene_model_from_trace_file("junk\n", {});
    LAPILLI_CHECK(empty && empty->scenes().empty());
    LAPILLI_CHECK_EQ(domain_set_jaccard({}, {}), 1.0);
}
} // namespace
} // namespace anatomia::dynamic
