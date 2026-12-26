#include "request_usage.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <chrono>
#include <utility>

#ifdef _WIN32
#include <process.h>
#else
#include <unistd.h>
#endif

namespace anatomia::web {
namespace {
bool letter(char ch) noexcept { return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z'); }

std::string day_file(std::chrono::system_clock::time_point now) {
    const auto date = std::chrono::year_month_day{std::chrono::floor<std::chrono::days>(now)};
    const auto two_digits = [](unsigned number) { return std::to_string(number + 100).substr(1); };
    return std::to_string(static_cast<int>(date.year())) + "-" +
           two_digits(static_cast<unsigned>(date.month())) + "-" +
           two_digits(static_cast<unsigned>(date.day())) + ".jsonl";
}

int process_id() noexcept {
#ifdef _WIN32
    return _getpid();
#else
    return getpid();
#endif
}
} // namespace

std::string caller_label(std::string_view value) {
    if (value.empty() || value.size() > 48 || !letter(value.front())) return "unknown";
    for (const char ch : value) {
        if (!letter(ch) && !(ch >= '0' && ch <= '9') && ch != '-' && ch != '_') return "unknown";
    }
    return lapilli::text::ascii_lower(value);
}

RequestRecorder request_recorder(std::filesystem::path logs_directory) {
    // Vestigium writer.ts: UTC day, one append per event. No URL, body or header fields.
    return [dir = std::move(logs_directory)](const lapilli::Json& event) {
        const auto now = std::chrono::system_clock::now();
        const auto ts =
            std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch());
        const lapilli::Json row = {{"ts", ts.count()},
                                   {"level", "info"},
                                   {"service", "anatomia"},
                                   {"channel", "app"},
                                   {"msg", "anatomia request completed"},
                                   {"pid", process_id()},
                                   {"ctx", event}};
        lapilli::fs::append_file(dir / "anatomia" / day_file(now),
                                 lapilli::json::stringify(row) + "\n");
    };
}

void record_request(const RequestRecorder& record, std::string_view method, std::string_view route,
                    std::string_view caller, int status, double duration_ms) noexcept {
    if (!record) return;
    try {
        const auto operation = std::string(method) + " " + std::string(route);
        record({{"transport", "http"},
                {"operation", operation},
                {"caller", caller_label(caller)},
                {"status", status},
                {"duration_ms", std::max(0.0, duration_ms)}});
    } catch (...) {
        // The call is already complete. An unavailable telemetry sink must not change its result.
        return;
    }
}

} // namespace anatomia::web
