#include "obs/vestigium.hpp"

#include "common/environment.hpp"
#include "obs/mutex.hpp"
#include "obs/utc.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/js_math.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <mutex>
#include <optional>

#ifdef _WIN32
#include <process.h>
#else
#include <unistd.h>
#endif

namespace anatomia::obs {
namespace {
namespace fs = std::filesystem;
using namespace std::chrono;
using lapilli::Json;

struct Writer {
    fs::path directory;
    bool capture_console = true;
    days retention{14};
    sys_days today;
};

// Thread-safety: thread-safe, non-reentrant. Shutdown and file rollover
// serialize with all writers, including the optional console adapter.
// ANATOMIA_ALLOW_GLOBAL: synchronization for the process-wide Vestigium output.
Mutex writer_mutex;
// ANATOMIA_ALLOW_GLOBAL: the single Vestigium log destination, explicitly installed.
__attribute__((guarded_by(writer_mutex))) std::optional<Writer> writer;

auto process_id() noexcept {
#ifdef _WIN32
    return ::_getpid();
#else
    return ::getpid();
#endif
}

std::string env(const char* key) {
    const auto raw = anatomia::read_environment_variable(key);
    return raw.value_or("");
}

bool testing() { return env("NODE_ENV") == "test" || env("VITEST") == "true"; }

std::string normalize(std::string path) {
    std::replace(path.begin(), path.end(), '\\', '/');
    if constexpr (fs::path::preferred_separator == '\\') return lapilli::text::ascii_lower(path);
    return path;
}

// Node 22 /[\p{Cc}\p{Cf}]/gu, including supplementary format characters.
// Keep the logger independent of the optional regex layer during startup.
bool control_or_format(char32_t point) noexcept {
    struct Range {
        char32_t first;
        char32_t last;
    };
    constexpr Range kRanges[] = {
        {0x0, 0x1f},        {0x7f, 0x9f},       {0xad, 0xad},       {0x600, 0x605},
        {0x61c, 0x61c},     {0x6dd, 0x6dd},     {0x70f, 0x70f},     {0x890, 0x891},
        {0x8e2, 0x8e2},     {0x180e, 0x180e},   {0x200b, 0x200f},   {0x202a, 0x202e},
        {0x2060, 0x2064},   {0x2066, 0x206f},   {0xfeff, 0xfeff},   {0xfff9, 0xfffb},
        {0x110bd, 0x110bd}, {0x110cd, 0x110cd}, {0x13430, 0x1343f}, {0x1bca0, 0x1bca3},
        {0x1d173, 0x1d17a}, {0xe0001, 0xe0001}, {0xe0020, 0xe007f}};
    return std::ranges::any_of(
        kRanges, [point](Range range) { return point >= range.first && point <= range.last; });
}

std::string truncated(std::string_view msg) {
    constexpr std::size_t kMaxBytes = 64U * 1024;
    constexpr auto kCut = kMaxBytes - 32;
    if (msg.size() <= kMaxBytes) return std::string{msg};
    return lapilli::text::sanitize_utf8(msg.substr(0, kCut)) + "…(truncated " +
           std::to_string(msg.size() - kCut) + ")";
}

void notice(std::string_view message) noexcept {
    try {
        std::cerr << vestigium_disabled_notice(message) << '\n';
    } catch (...) {
        // A broken stderr must not prevent the original command from running.
        return;
    }
}

// Only Anatomia's own dated logs are eligible. Never follow links or remove
// another service's files. UTC rollover is the only time the cutoff changes.
void sweep(const Writer& output) {
    std::error_code ec;
    if (fs::is_symlink(output.directory, ec) || ec) return;
    for (fs::directory_iterator it(output.directory, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code item_error;
        if (!fs::is_regular_file(it->symlink_status(item_error))) continue;
        const auto name = lapilli::fs::to_utf8(it->path().filename());
        if (name.size() < 10) continue;
        const auto extension = name.substr(10);
        if (extension != ".jsonl" && extension != ".jsonl.gz") continue;
        const auto date = detail::parse_day(name.substr(0, 10));
        if (date && *date < output.today - output.retention) {
            fs::remove(it->path(), item_error);
        }
    }
}

fs::path day_file(const Writer& output) {
    return output.directory / (detail::utc_day(output.today) + ".jsonl");
}

void write_line(std::string_view level, std::string_view msg, const Json& ctx,
                bool console) noexcept {
    try {
        LockGuard lock(writer_mutex);
        if (!writer || (console && !writer->capture_console)) return;
        const auto now = system_clock::now();
        const auto day = floor<days>(now);
        if (writer->today != day) {
            writer->today = day;
            sweep(*writer);
        }
        const auto channel = console && (level == "warn" || level == "error") ? "stderr" : "app";
        Json record = {{"ts", duration_cast<milliseconds>(now.time_since_epoch()).count()},
                       {"level", level},
                       {"service", "anatomia"},
                       {"channel", channel},
                       {"msg", truncated(msg)},
                       {"pid", process_id()}};
        if (!ctx.is_null()) record["ctx"] = ctx;
        try {
            lapilli::fs::append_file(day_file(*writer), lapilli::json::stringify(record) + "\n");
        } catch (const lapilli::fs::FsError& error) {
            writer.reset();
            notice(error.what());
        }
    } catch (...) {
        // Never propagate an exception from optional logging.
        return;
    }
}

std::string exception_message(std::exception_ptr error) {
    if (!error) return "unknown error";
    try {
        std::rethrow_exception(error);
    } catch (const std::exception& e) {
        return e.what();
    } catch (...) {
        return "unknown error";
    }
}

[[noreturn]] void log_terminate() noexcept {
    try {
        const auto reason = exception_message(std::current_exception());
        vg_crash("uncaughtException", reason);
        std::cerr << "[anatomia-crash] uncaughtException " << reason << '\n';
        vg_shutdown();
    } catch (...) {
        std::_Exit(1);
    }
    std::_Exit(1);
}
} // namespace

// Keep only the first line and replace control and format characters one
// Unicode scalar at a time so a logger failure cannot decorate the terminal.
std::string vestigium_disabled_notice(std::string_view raw) {
    const auto text = lapilli::text::to_utf16(raw);
    std::u16string summary;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const auto start = i;
        char32_t point = text[i];
        if (point == '\r' || point == '\n' || point == 0x2028 || point == 0x2029) break;
        if (point >= 0xd800 && point <= 0xdbff && i + 1 < text.size()) {
            point = 0x10000 + (point - 0xd800) * 1024 + (text[++i] - 0xdc00);
        }
        if (control_or_format(point))
            summary.push_back(u' ');
        else
            summary.append(text, start, i - start + 1);
    }
    const auto message = lapilli::text::js_trim(lapilli::text::to_utf8(summary));
    return "[anatomia/vestigium] Vg ログ無効 (解析は継続): " +
           (message.empty() ? std::string{"unknown error"} : message);
}

bool is_vg_log_write_failure(const Json& error, std::string_view logs_dir) {
    constexpr std::array kCodes{"EPERM", "EACCES", "EBUSY", "EMFILE", "ENFILE", "ENOSPC", "EROFS"};
    if (logs_dir.empty() || !error.contains("code") || !error.at("code").is_string() ||
        !error.contains("path") || !error.at("path").is_string())
        return false;
    const auto code = error.at("code").get<std::string>();
    if (std::ranges::find(kCodes, code) == kCodes.end()) return false;
    auto root = normalize(std::string{logs_dir});
    while (root.ends_with('/')) root.pop_back();
    const auto target = normalize(error.at("path").get<std::string>());
    return !target.empty() && (target == root || target.starts_with(root + "/"));
}

// Resolve the SDK defaults once and publish the writer only after its first
// file can be opened. A disabled logger leaves the CLI exit status unchanged.
void init_vestigium(InitVestigiumOptions options) noexcept {
    try {
        LockGuard lock(writer_mutex);
        if (writer || env("ANATOMIA_VESTIGIUM") == "0" || testing()) return;
        const auto configured = env("VESTIGIUM_LOGS_DIR");
        const auto root =
            fs::absolute(lapilli::fs::from_utf8(
                             lapilli::text::js_trim(configured).empty() ? "logs" : configured))
                .lexically_normal();
        auto retention = lapilli::js_math::js_to_number(env("VESTIGIUM_RETENTION_DAYS"));
        if (retention == 0 || std::isnan(retention)) retention = 14;
        if (!lapilli::js_math::js_is_integer(retention) || retention < 0 || retention > 3650) {
            notice("Invalid VESTIGIUM_RETENTION_DAYS");
            return;
        }
        Writer next{root / "anatomia", options.capture_console, days{static_cast<int>(retention)},
                    floor<days>(system_clock::now())};
        lapilli::fs::append_file(day_file(next), "");
        sweep(next);
        writer.emplace(std::move(next));
    } catch (const std::exception& error) {
        notice(error.what());
    } catch (...) {
        notice("unknown error");
    }
}

void vg_write(std::string_view level, std::string_view msg, const Json& ctx) noexcept {
    write_line(level, msg, ctx, false);
}

void vg_console(std::string_view method, std::string_view msg) noexcept {
    try {
        write_line(method == "log" ? "info" : method, msg, nullptr, true);
        auto& stream =
            method == "error" || method == "warn" || method == "trace" ? std::cerr : std::cout;
        stream << msg << '\n';
    } catch (...) {
        return;
    }
}

void vg_crash(std::string_view kind, const Json& reason, const Json& ctx) noexcept {
    try {
        const auto message =
            reason.is_string() ? reason.get<std::string>() : lapilli::json::stringify(reason);
        Json details = {{"kind", kind}};
        if (ctx.is_object()) details.update(ctx);
        details["message"] = message;
        vg_write("fatal", "[anatomia-crash] " + std::string{kind} + ": " + message, details);
    } catch (...) {
        return;
    }
}

void detail::start_span(std::string_view name, const Json& ctx) noexcept {
    try {
        vg_write("debug", std::string{name} + " start", ctx);
    } catch (...) {
        return;
    }
}

void detail::finish_span(std::string_view name, const Json& ctx, system_clock::time_point start,
                         std::exception_ptr error) noexcept {
    try {
        auto metadata = ctx.is_object() ? ctx : Json::object();
        metadata["duration_ms"] =
            (floor<milliseconds>(system_clock::now()) - floor<milliseconds>(start)).count();
        if (error)
            vg_crash(name, exception_message(error), metadata);
        else
            vg_write("debug", std::string{name} + " done", metadata);
    } catch (...) {
        return;
    }
}

void install_crash_logging() {
    // ANATOMIA_ALLOW_GLOBAL: once-only installation of the process termination logger.
    static std::once_flag installed;
    std::call_once(installed, [] {
        if (!testing()) std::set_terminate(log_terminate);
    });
}

bool vg_enabled() noexcept {
    try {
        LockGuard lock(writer_mutex);
        return writer.has_value();
    } catch (...) {
        return false;
    }
}

void vg_shutdown() noexcept {
    try {
        LockGuard lock(writer_mutex);
        writer.reset();
    } catch (...) {
        return;
    }
}
} // namespace anatomia::obs
