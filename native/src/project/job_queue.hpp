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

// One requested piece of project work, from its registration to its outcome.
struct Job {
    enum class State { Queued, Running, Done, Failed };
    std::string id;
    std::string project_id;
    State state = State::Queued;
    std::optional<std::string> phase;
    std::string enqueued_at;
    std::optional<std::string> started_at;
    std::optional<std::string> finished_at;
    std::optional<std::string> error;
    // The counts that a finished job reports, in their wire form.
    std::optional<Json> result;
};

[[nodiscard]] std::string_view to_string(Job::State state) noexcept;
[[nodiscard]] Json encode(const Job& job);

// Milliseconds since the Unix epoch, and Date.prototype.toISOString() of them.
[[nodiscard]] std::int64_t epoch_milliseconds();
[[nodiscard]] std::string iso_timestamp(std::int64_t milliseconds);

// Runs one job at a time on its own thread, so a poll never waits for an analysis or a prepare.
// Thread-safety: every member may be called from any thread. The runner is called without the
// queue's lock and must synchronize its own access to a shared project manager.
class JobQueue {
public:
    using SetPhase = std::function<void(std::string_view)>;
    // A failed job returns its diagnostic.
    using Runner = std::function<Expected<Json, std::string>(const std::string& project_id,
                                                             const SetPhase& set_phase)>;
    // Milliseconds since the Unix epoch.
    using Clock = std::function<std::int64_t()>;

    // The prefix starts every job id.
    JobQueue(std::string prefix, Runner runner, Clock now = {});
    // Drops the queued jobs and waits for the running one.
    ~JobQueue();
    JobQueue(const JobQueue&) = delete;
    JobQueue& operator=(const JobQueue&) = delete;
    JobQueue(JobQueue&&) = delete;
    JobQueue& operator=(JobQueue&&) = delete;

    // Add a job, or return the one of this project that has not finished yet.
    Job enqueue(const std::string& project_id);
    // Unfinished jobs and the latest finished ones, in registration order.
    [[nodiscard]] std::vector<Job> jobs() const;
    // Whether a job is queued or running.
    [[nodiscard]] bool active() const;

private:
    void drain(const std::stop_token& stop);
    void run(const std::string& id, const std::string& project_id);
    void trim_history();
    // Requires mutex_. A job stays in the list until it has finished.
    [[nodiscard]] Job& job(std::string_view id);

    std::string prefix_;
    Runner runner_;
    Clock now_;
    mutable std::mutex mutex_;
    std::condition_variable_any wake_;
    std::vector<Job> jobs_;
    std::size_t sequence_ = 0;
    bool draining_ = false;
    // Joined first, while the members above are alive.
    std::jthread worker_;
};

} // namespace anatomia::project
