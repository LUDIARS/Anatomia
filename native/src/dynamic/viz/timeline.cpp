#include "dynamic/viz/timeline.hpp"

#include "dynamic/viz/window.hpp"

#include <lapilli/ordered.hpp>

#include <utility>

namespace anatomia::dynamic {
TimelineData build_timeline(std::span<const StitchedFrame> stitched_frames,
                            std::optional<double> window) {
    TimelineData out;
    lapilli::OrderedSet<std::string> seen;
    for (const auto& source : stitched_frames.subspan(
             detail::window_start(stitched_frames.size(), window.value_or(0)))) {
        TimelineFrame frame{source.frame_id,
                            source.frame_begin_us,
                            source.frame_end_us,
                            {},
                            source.frame_end_us - source.frame_begin_us};
        for (const auto& domain : source.active_domains) {
            seen.add(domain);
            frame.bars.push_back({domain, source.domain_times.get_copy(domain).value_or(0)});
        }
        out.frames.push_back(std::move(frame));
    }
    out.domains = seen.values();
    return out;
}
} // namespace anatomia::dynamic
