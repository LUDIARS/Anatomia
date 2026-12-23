#pragma once

#include <lapilli/json.hpp>
#include <lapilli/process.hpp>

#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::cache {

// Token counts from one provider reply or from a complete transcript.
struct LlmUsage {
    double input_tokens = 0;
    double output_tokens = 0;
    double cache_read_tokens = 0;
    double cache_creation_tokens = 0;
};

using CacheEvent = lapilli::Json;

// Thread-safety: thread-safe, non-reentrant. Failed log writes are best effort.
class ICacheTranscript {
public:
    ICacheTranscript() = default;
    ICacheTranscript(const ICacheTranscript&) = delete;
    ICacheTranscript& operator=(const ICacheTranscript&) = delete;
    ICacheTranscript(ICacheTranscript&&) = delete;
    ICacheTranscript& operator=(ICacheTranscript&&) = delete;
    virtual ~ICacheTranscript() noexcept = default;
    // Append one event in JSONL format when the sink is enabled.
    virtual void record(const CacheEvent& event) noexcept = 0;
    // Wait for any append already in progress.
    virtual void flush() noexcept = 0;
};
using CacheTranscript = ICacheTranscript;

// Keep the fallback session even when recording is disabled.
struct ResolvedTranscript {
    std::shared_ptr<CacheTranscript> transcript;
    std::string session;
    bool enabled = false;
};

// Provide an inert sink when logging is disabled.
[[nodiscard]] std::shared_ptr<CacheTranscript> create_null_transcript();
// Append to the requested file without creating a missing parent.
[[nodiscard]] std::shared_ptr<CacheTranscript> create_jsonl_transcript(std::string_view path);
// Prefer the explicit session over the process and base-36 timestamp.
[[nodiscard]] std::string resolve_session_id(
    const lapilli::process::EnvList& env = lapilli::process::current_environment());
// Select the log path and session from one environment snapshot.
[[nodiscard]] ResolvedTranscript resolve_transcript(
    const lapilli::process::EnvList& env = lapilli::process::current_environment());
// Keep get and llm rows in file order while skipping malformed JSONL lines.
[[nodiscard]] std::vector<CacheEvent> read_events(std::string_view path);

} // namespace anatomia::cache
