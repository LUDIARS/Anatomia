#include "dynamic/json.hpp"

namespace anatomia::dynamic {
namespace {
Json nullable(const std::optional<std::string>& value) {
    if (value) return *value;
    return nullptr;
}
} // namespace

Json patches_json(std::span<const InjectionPatch> patches) {
    auto out = Json::array();
    for (const auto& patch : patches)
        out.push_back({{"filePath", patch.file_path}, {"line", patch.line}, {"code", patch.code}});
    return out;
}

Json timeline_json(const TimelineData& timeline) {
    auto frames = Json::array();
    for (const auto& frame : timeline.frames) {
        auto bars = Json::array();
        for (const auto& bar : frame.bars)
            bars.push_back({{"domain", bar.domain}, {"durationUs", bar.duration_us}});
        frames.push_back({{"frameId", frame.frame_id},
                          {"frameBeginUs", frame.frame_begin_us},
                          {"frameEndUs", frame.frame_end_us},
                          {"bars", std::move(bars)},
                          {"totalUs", frame.total_us}});
    }
    return {{"frames", std::move(frames)}, {"domains", timeline.domains}};
}

Json overlay_json(const ActiveOverlay& overlay) {
    return {{"litAnchors", overlay.lit_anchors},
            {"dimAnchors", overlay.dim_anchors},
            {"litCount", overlay.lit_count},
            {"totalCount", overlay.total_count}};
}

Json where_json(const WhereLabel& where) {
    return {{"frameId", where.frame_id},
            {"domain", nullable(where.domain)},
            {"functionAnchorId", nullable(where.function_anchor_id)},
            {"label", where.label},
            {"phase", nullable(where.phase)}};
}

} // namespace anatomia::dynamic
