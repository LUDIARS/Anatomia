#pragma once

#include <chrono>
#include <optional>
#include <string>
#include <string_view>

namespace anatomia::obs::detail {

// Accept only canonical YYYY-MM-DD names and real Gregorian dates. This is
// also the path boundary for report reads and retention cleanup.
inline std::optional<std::chrono::sys_days> parse_day(std::string_view text) noexcept {
    if (text.size() != 10 || text[4] != '-' || text[7] != '-') return {};
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (i != 4 && i != 7 && (text[i] < '0' || text[i] > '9')) return {};
    }
    const auto pair = [&](std::size_t offset) {
        return (text[offset] - '0') * 10 + (text[offset + 1] - '0');
    };
    const std::chrono::year_month_day day =
        std::chrono::year{pair(0) * 100 + pair(2)} / pair(5) / pair(8);
    if (!day.ok()) return {};
    return std::chrono::sys_days{day};
}

// Use a fixed-width UTC date so daily log names sort chronologically.
inline std::string utc_day(std::chrono::sys_days days) {
    const std::chrono::year_month_day day{days};
    const auto pair = [](unsigned n) { return std::to_string(100 + n).substr(1); };
    return std::to_string(10000 + static_cast<int>(day.year())).substr(1) + "-" +
           pair(static_cast<unsigned>(day.month())) + "-" + pair(static_cast<unsigned>(day.day()));
}

} // namespace anatomia::obs::detail
