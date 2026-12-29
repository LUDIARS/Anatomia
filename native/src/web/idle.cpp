#include "idle.hpp"

#include <lapilli/js_math.hpp>

#include <algorithm>
#include <cmath>

namespace anatomia::web {

double resolve_idle_ms(std::string_view raw) {
    if (raw.empty()) return kDefaultIdleMs;
    const double parsed = lapilli::js_math::js_to_number(raw);
    return std::isfinite(parsed) && parsed > 0 ? parsed : 0;
}

double check_interval_ms(double idle_ms) noexcept { return std::min(idle_ms, 60'000.0); }

bool should_shutdown(double last_access_ms, double now_ms, double idle_ms) noexcept {
    return idle_ms > 0 && now_ms - last_access_ms >= idle_ms;
}

} // namespace anatomia::web
