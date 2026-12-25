#pragma once

#include <string_view>

namespace anatomia::web {

inline constexpr double kDefaultIdleMs = 3 * 60 * 60 * 1000;

// Resolve the idle window from ANATOMIA_IDLE_SHUTDOWN_MS using JS Number semantics.
[[nodiscard]] double resolve_idle_ms(std::string_view raw);
// Poll at most once per idle window, capped at one minute.
[[nodiscard]] double check_interval_ms(double idle_ms) noexcept;
// Check the inclusive deadline. A nonpositive window disables shutdown.
[[nodiscard]] bool should_shutdown(double last_access_ms, double now_ms, double idle_ms) noexcept;

} // namespace anatomia::web
