#pragma once

#include "common/expected.hpp"
#include "common/types.hpp"

#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <stop_token>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace anatomia::project {

// Counts reported for a finished analysis.
struct AnalysisJobResult {
    std::size_t files = 0;
    std::size_t functions = 0;
};

// One requested analysis, from its registration to its outcome.
struct AnalysisJob {
    enum class State { Queued, Running, Done, Failed };
    std::string id;
    std::string project_id;
    State state = State::Queued;
    std::optional<std::string> phase;
    std::string enqueued_at;
    std::optional<std::string> started_at;
    std::optional<std::string> finished_at;
    std::optional<std::string> error;
    std::optional<AnalysisJobResult> result;
};

[[nodiscard]] std::string_view to_string(AnalysisJob::State state) noexcept;
[[nodiscard]] Json encode(const AnalysisJob& job);

// Runs one analysis at a time on its own thread, so a poll never waits for an analysis.
// Thread-safety: every member may be called from any thread. The runner is called without the
// queue's lock and must synchronize its own access to a shared project manager.
class AnalysisQueue {
public:
    using SetPhase = std::function<void(std::string_view)>;
    // A failed analysis returns its diagnostic.
    using Runner = std::function<Expected<AnalysisJobResult, std::string>(
        const std::string& project_id, const SetPhase& set_phase)>;
    // Milliseconds since the Unix epoch.
    using Clock = std::function<std::int64_t()>;

    explicit AnalysisQueue(Runner runner, Clock now = {});
    // Drops the queued jobs and waits for the running one.
    ~AnalysisQueue();
    AnalysisQueue(const AnalysisQueue&) = delete;
    AnalysisQueue& operator=(const AnalysisQueue&) = delete;
    AnalysisQueue(AnalysisQueue&&) = delete;
    AnalysisQueue& operator=(AnalysisQueue&&) = delete;

    // Add a job, or return the one of this project that has not finished yet.
    AnalysisJob enqueue(const std::string& project_id);
    // Unfinished jobs and the latest finished ones, in registration order.
    [[nodiscard]] std::vector<AnalysisJob> jobs() const;
    // Whether a job is queued or running.
    [[nodiscard]] bool active() const;

private:
    void drain(const std::stop_token& stop);
    void run(const std::string& id, const std::string& project_id);
    void trim_history();
    // Requires mutex_. A job stays in the list until it has finished.
    [[nodiscard]] AnalysisJob& job(std::string_view id);
    [[nodiscard]] std::string timestamp() const;

    Runner runner_;
    Clock now_;
    mutable std::mutex mutex_;
    std::condition_variable_any wake_;
    std::vector<AnalysisJob> jobs_;
    std::size_t sequence_ = 0;
    bool draining_ = false;
    // Joined first, while the members above are alive.
    std::jthread worker_;
};

} // namespace anatomia::project
