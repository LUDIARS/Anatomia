#include "transcript.hpp"

#include "json_order.hpp"
#include "obs/mutex.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/text.hpp>

#include <charconv>
#include <chrono>
#include <filesystem>
#include <optional>
#include <utility>

#ifdef _WIN32
#include <process.h>
#else
#include <unistd.h>
#endif

namespace anatomia::cache {
namespace {
// Each append completes before the next one starts. Taking the same lock in
// flush waits for outstanding writers, with no background thread at shutdown.
class Transcript final : public ICacheTranscript {
public:
    explicit Transcript(std::optional<std::filesystem::path> path) : path_(std::move(path)) {}

    void record(const CacheEvent& event) noexcept override {
        if (!path_) return;
        try {
            const auto value = CacheValue::from_json(event);
            if (value) record_value(*value);
        } catch (...) {
            return;
        }
    }

    void record_value(const CacheValue& event) noexcept override {
        if (!path_) return;
        try {
            const obs::LockGuard lock(mutex_);
            lapilli::fs::append_file(*path_, event.stringify() + "\n", false);
        } catch (...) {
            // A read-only or missing log directory must not interrupt a cache lookup.
            return;
        }
    }

    void flush() noexcept override { const obs::LockGuard lock(mutex_); }

private:
    const std::optional<std::filesystem::path> path_;
    obs::Mutex mutex_;
};

std::string ephemeral_id() {
    const auto millis = std::chrono::duration_cast<std::chrono::milliseconds>(
                            std::chrono::system_clock::now().time_since_epoch())
                            .count();
    char time[32]{};
    const auto converted = std::to_chars(std::begin(time), std::end(time), millis, 36);
#ifdef _WIN32
    const auto pid = _getpid();
#else
    const auto pid = getpid();
#endif
    return std::to_string(pid) + "-" + std::string(time, converted.ptr);
}
} // namespace

std::shared_ptr<ICacheTranscript> create_null_transcript() {
    return std::make_shared<Transcript>(std::nullopt);
}

std::shared_ptr<ICacheTranscript> create_jsonl_transcript(std::string_view path) {
    return std::make_shared<Transcript>(lapilli::fs::from_utf8(path));
}

std::string resolve_session_id(const lapilli::process::EnvList& env) {
    const auto explicit_id =
        lapilli::text::js_trim(lapilli::process::env_get(env, "ANATOMIA_SESSION_ID").value_or(""));
    return explicit_id.empty() ? ephemeral_id() : explicit_id;
}

ResolvedTranscript resolve_transcript(const lapilli::process::EnvList& env) {
    const auto path =
        lapilli::text::js_trim(lapilli::process::env_get(env, "ANATOMIA_CACHE_LOG").value_or(""));
    return {.transcript = path.empty() ? create_null_transcript() : create_jsonl_transcript(path),
            .session = resolve_session_id(env),
            .enabled = !path.empty()};
}

void ICacheTranscript::record_value(const CacheValue& event) noexcept {
    try {
        const auto normal = event.as_json();
        if (normal) record(*normal);
    } catch (...) {
        return;
    }
}

namespace {
void retain(std::vector<CacheEvent>& events, CacheValue&& value) {
    auto normal = value.as_json();
    if (normal) events.push_back(std::move(*normal));
}

void retain(std::vector<CacheValue>& events, CacheValue&& value) {
    events.push_back(std::move(value));
}

// Only these two event types participate in Node's transcript.
bool is_event(const CacheValue& row) {
    const auto kind = row.member(u"kind");
    if (!kind) return false;
    const auto name = kind->text();
    return name == u"get" || name == u"llm";
}

// Keep one row at a time, trim as Node does, and skip only the malformed rows.
template <class Event>
Expected<std::vector<Event>, CacheError> read_log(std::string_view path) {
    const auto raw = lapilli::fs::read_file(lapilli::fs::from_utf8(path), lapilli::unlimited);
    if (raw.status != lapilli::fs::ReadStatus::ok) return Unexpected{CacheError::ReadError};
    std::string_view remaining(raw.bytes);
    std::vector<Event> events;
    while (!remaining.empty()) {
        const auto end = remaining.find('\n');
        const auto bytes = remaining.substr(0, end);
        remaining = end == remaining.npos ? std::string_view{} : remaining.substr(end + 1);
        if (!lapilli::text::is_valid_utf8(bytes)) continue;
        const auto line = lapilli::text::js_trim(bytes);
        if (line.empty()) continue;
        auto event =
            CacheValue::parse(line, {.max_bytes = line.size(), .max_elements = line.size()});
        if (!event && event.error() == CacheError::Internal) return Unexpected{event.error()};
        if (event && is_event(*event)) retain(events, std::move(*event));
    }
    return events;
}

} // namespace

Expected<std::vector<CacheValue>, CacheError> read_event_values(std::string_view path) noexcept {
    try {
        return read_log<CacheValue>(path);
    } catch (...) {
        return Unexpected{CacheError::Internal};
    }
}

std::vector<CacheEvent> read_events(std::string_view path) {
    auto events = read_log<CacheEvent>(path);
    if (!events) return {};
    return std::move(*events);
}
} // namespace anatomia::cache
