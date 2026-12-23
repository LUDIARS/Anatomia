#include "transcript.hpp"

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
class Transcript final : public CacheTranscript {
public:
    explicit Transcript(std::optional<std::filesystem::path> path) : path_(std::move(path)) {}

    void record(const CacheEvent& event) noexcept override {
        if (!path_) return;
        try {
            const obs::LockGuard lock(mutex_);
            lapilli::fs::append_file(*path_, lapilli::json::stringify(event) + "\n", false);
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

std::shared_ptr<CacheTranscript> create_null_transcript() {
    return std::make_shared<Transcript>(std::nullopt);
}

std::shared_ptr<CacheTranscript> create_jsonl_transcript(std::string_view path) {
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

// Keep get and llm rows in file order while skipping malformed JSONL lines.
std::vector<CacheEvent> read_events(std::string_view path) {
    const auto raw = lapilli::fs::read_file(lapilli::fs::from_utf8(path), lapilli::unlimited);
    std::vector<CacheEvent> events;
    if (raw.status != lapilli::fs::ReadStatus::ok) return events;
    std::string_view remaining(raw.bytes);
    while (!remaining.empty()) {
        const auto end = remaining.find('\n');
        const auto line =
            lapilli::text::js_trim(lapilli::text::sanitize_utf8(remaining.substr(0, end)));
        remaining = end == remaining.npos ? std::string_view{} : remaining.substr(end + 1);
        if (line.empty()) continue;
        auto event =
            lapilli::json::try_parse(line, {.max_bytes = line.size(), .max_elements = line.size()});
        if (!event || !event->is_object()) continue;
        const auto kind = event->find("kind");
        if (kind != event->end() && (*kind == "get" || *kind == "llm"))
            events.push_back(std::move(*event));
    }
    return events;
}
} // namespace anatomia::cache
