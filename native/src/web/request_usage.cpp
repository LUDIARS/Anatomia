#include "request_usage.hpp"

#include "obs/request_usage_report.hpp"
#include "obs/utc.hpp"
#include "obs/vestigium.hpp"
#include "web/routes/app.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/text.hpp>
#include <lapilli/url.hpp>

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

lapilli::http::ServerResponse request_usage_report(const lapilli::http::ServerRequest& request) {
    const auto today = obs::detail::utc_day(
        std::chrono::floor<std::chrono::days>(std::chrono::system_clock::now()));
    const auto query = lapilli::url::parse_query(request.query);
    const auto from = lapilli::url::query_get(query, "from").value_or(today);
    const auto to = lapilli::url::query_get(query, "to").value_or(today);
    const auto days = obs::usage_days(from, to);
    if (!days)
        return error_response("Use an inclusive UTC date range of 1 to 31 days (YYYY-MM-DD)", 400);

    auto report = obs::read_usage_report(*days);
    if (!report) return error_response("Request log could not be read", 503);
    lapilli::Json response{{"loggingEnabled", obs::vg_enabled()}};
    response.update(*report);
    return json_response(response);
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
        const auto day = obs::detail::utc_day(std::chrono::floor<std::chrono::days>(now));
        lapilli::fs::append_file(dir / "anatomia" / (day + ".jsonl"),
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
