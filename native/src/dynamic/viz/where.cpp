#include "dynamic/viz/where.hpp"

#include "domains/core/assignment.hpp"
#include "domains/core/card.hpp"

#include <lapilli/text.hpp>

#include <algorithm>

namespace anatomia::dynamic {
WhereLabel build_where(double frame_id, std::span<const std::string> active_zones,
                       std::span<const domains::DomainCard> cards,
                       std::optional<std::string_view> phase) {
    WhereLabel out{frame_id, {}, {}, {}, {}};
    if (!active_zones.empty()) {
        out.function_anchor_id = active_zones.back();
        out.domain = domains::kUnassignedDomain;
        for (const auto& card : cards) {
            if (std::ranges::find(card.key_anchors, *out.function_anchor_id, &AnchorId::value) !=
                card.key_anchors.end()) {
                out.domain = card.domain;
                break;
            }
        }
    }
    constexpr auto display_length = 12;
    const auto name = out.function_anchor_id && !out.function_anchor_id->empty()
                          ? lapilli::text::js_slice(*out.function_anchor_id, 0, display_length)
                          : "?";
    out.label = "frame " + lapilli::json::number_to_js_string(frame_id) +
                " -> domain=" + out.domain.value_or("?") + " / function=" + name;
    if (phase) {
        out.phase = *phase;
        out.label += " / phase=" + lapilli::text::js_slice(*phase, 0, display_length);
    }
    return out;
}
} // namespace anatomia::dynamic
