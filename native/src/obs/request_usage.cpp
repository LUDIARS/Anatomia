#include "obs/request_usage.hpp"

#include "obs/vestigium.hpp"

#include <lapilli/text.hpp>

#include <chrono>
#include <cstdlib>

namespace anatomia::obs {

// Only short ASCII identifiers may reach the report. Reject the entire value
// when it resembles a runtime version, path or free-form client description.
std::string caller_label(std::string_view value) {
    if (value.empty() || value.size() > 48) return "unknown";
    const auto lower = lapilli::text::ascii_lower(value);
    if (lower.front() < 'a' || lower.front() > 'z') return "unknown";
    for (const auto ch : lower) {
        if ((ch < 'a' || ch > 'z') && (ch < '0' || ch > '9') && ch != '-' && ch != '_') {
            return "unknown";
        }
    }
    return lower;
}

std::string caller_from_env() {
    const auto* value = std::getenv("ANATOMIA_CALLER");
    return value ? value : "";
}

double detail::monotonic_ms() noexcept {
    return std::chrono::duration<double, std::milli>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

void record_request(const RequestEvent& event) noexcept {
    try {
        vg_write("info", kRequestEvent,
                 {{"transport", event.transport},
                  {"operation", event.operation},
                  {"caller", event.caller},
                  {"status", event.status},
                  {"duration_ms", event.duration_ms}});
    } catch (...) {
        // Allocation failure while constructing the context is also optional.
        return;
    }
}
} // namespace anatomia::obs
