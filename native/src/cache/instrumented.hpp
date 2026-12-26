#pragma once
#include "store.hpp"
#include "transcript.hpp"

#include <atomic>
#include <functional>
#include <variant>

namespace anatomia::cache {

// Thread-safety: thread-safe, non-reentrant. Counters can be shared by multiple stores.
struct CacheCounters {
    std::atomic<std::size_t> gets{0};
    std::atomic<std::size_t> hits{0};
    std::atomic<std::size_t> misses{0};
};

using SessionSource = std::variant<std::string, std::function<std::string()>>;
// Resolve the session on each lookup if the caller provides a function.
struct InstrumentOptions {
    std::string ns;
    std::shared_ptr<ICacheTranscript> transcript;
    SessionSource session;
    std::optional<std::string> model;
    std::shared_ptr<CacheCounters> counters;
};
// The wrapper and its shared counters have independent lifetimes.
struct InstrumentedStore {
    std::shared_ptr<ICacheStore> store;
    std::shared_ptr<CacheCounters> counters;
};

// Start a fresh set of metrics for one or more stores.
[[nodiscard]] std::shared_ptr<CacheCounters> create_counters();
// Return zero before the first lookup.
[[nodiscard]] double hit_rate(const CacheCounters& counters);
// Record reads, including misses, without counting writes.
[[nodiscard]] InstrumentedStore instrument_store(std::shared_ptr<ICacheStore> inner,
                                                 InstrumentOptions options);
} // namespace anatomia::cache
