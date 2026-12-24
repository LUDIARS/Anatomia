#include "dynamic/stitch.hpp"

#include "domains/core/card.hpp"

#include <algorithm>

namespace anatomia::dynamic {
StitchedFrame stitch_frame(const DecodedFrame& frame, std::span<const domains::DomainCard> cards) {
    StitchedFrame out{frame.frame_id, frame.frame_begin_us, frame.frame_end_us, {}, {}, {}};
    double max_time = -1;
    for (const auto& anchor : frame.active_zone_set) {
        const auto card = std::ranges::find_if(cards, [&](const auto& candidate) {
            return std::ranges::find(candidate.key_anchors, anchor, &AnchorId::value) !=
                   candidate.key_anchors.end();
        });
        const double time = frame.zone_times.get_copy(anchor).value_or(0);
        if (card != cards.end()) {
            auto& totals = out.domain_times;
            if (!totals.has(card->domain)) out.active_domains.push_back(card->domain);
            totals.set(card->domain, totals.get_copy(card->domain).value_or(0) + time);
        }
        if (time > max_time) {
            max_time = time;
            out.hot_zone = HotZone{anchor, card != cards.end() ? card->domain : "", time};
        }
    }
    return out;
}
} // namespace anatomia::dynamic
