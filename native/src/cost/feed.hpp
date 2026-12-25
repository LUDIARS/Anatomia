#pragma once

#include "obs/mutex.hpp"

#include <lapilli/json.hpp>

#include <filesystem>
#include <memory>
#include <optional>
#include <vector>

namespace anatomia::cost {

// Keep the wire object intact. Producers can add keys, and even older lines
// containing just service and sessionId are readable through this interface.
using CostFeedEntry = lapilli::Json;

// Thread-safety: thread-safe, non-reentrant. Appends and snapshots are serialized.
class CostFeed {
public:
    CostFeed() = default;
    // Use an append-only JSONL file shared with other producer processes.
    explicit CostFeed(std::filesystem::path path);

    // Append a cumulative session summary. A failed file write is best effort.
    void record(CostFeedEntry entry);
    // Snapshot all readable rows in append order, including superseded values.
    [[nodiscard]] std::vector<CostFeedEntry> read() const;
    // Wait for any in-progress append to close its file.
    void flush() const;

private:
    mutable obs::Mutex mutex_;
    std::optional<std::filesystem::path> path_ __attribute__((guarded_by(mutex_)));
    std::vector<CostFeedEntry> entries_ __attribute__((guarded_by(mutex_)));
};

// Skip incomplete rows and return an empty snapshot when the file cannot be read.
[[nodiscard]] std::vector<CostFeedEntry> read_cost_entries(
    const std::filesystem::path& path) noexcept;
// Create an independent feed scoped to the lifetime of its handles.
[[nodiscard]] std::shared_ptr<CostFeed> create_memory_cost_feed();
// Open a file-backed feed without discarding earlier process output.
[[nodiscard]] std::shared_ptr<CostFeed> create_jsonl_cost_feed(std::filesystem::path path);
// Resolve ANATOMIA_COST_LOG once, using process memory for a blank setting.
[[nodiscard]] std::shared_ptr<CostFeed> get_cost_feed();
// Drop the cached destination so the next test can resolve a new environment.
void reset_cost_feed();

} // namespace anatomia::cost
