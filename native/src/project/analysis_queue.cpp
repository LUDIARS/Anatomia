#include "project/analysis_queue.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <stdexcept>
#include <utility>

namespace anatomia::project {
namespace {
using State = AnalysisJob::State;
constexpr std::size_t kHistoryLimit = 30;

std::int64_t system_now() {
    using namespace std::chrono;
    return floor<milliseconds>(system_clock::now()).time_since_epoch().count();
}

std::string padded(std::int64_t value, std::size_t width) {
    auto text = std::to_string(value);
    return text.size() < width ? std::string(width - text.size(), '0') + text : text;
}

bool finished(const AnalysisJob& job) {
    return job.state == State::Done || job.state == State::Failed;
}

Json nullable(const std::optional<std::string>& value) {
    return value ? Json(*value) : Json(nullptr);
}
} // namespace

std::string_view to_string(AnalysisJob::State state) noexcept {
    switch (state) {
        case State::Queued: return "queued";
        case State::Running: return "running";
        case State::Done: return "done";
        case State::Failed: return "failed";
    }
    return "failed";
}

Json encode(const AnalysisJob& job) {
    const auto result =
        job.result ? Json{{"files", job.result->files}, {"functions", job.result->functions}}
                   : Json(nullptr);
    return {{"id", job.id},
            {"projectId", job.project_id},
            {"state", to_string(job.state)},
            {"phase", nullable(job.phase)},
            {"enqueuedAt", job.enqueued_at},
            {"startedAt", nullable(job.started_at)},
            {"finishedAt", nullable(job.finished_at)},
            {"error", nullable(job.error)},
            {"result", result}};
}

AnalysisQueue::AnalysisQueue(Runner runner, Clock now)
    : runner_(std::move(runner)), now_(now ? std::move(now) : Clock{system_now}) {
    if (!runner_) throw std::invalid_argument("missing analysis runner");
}

AnalysisQueue::~AnalysisQueue() {
    worker_.request_stop();
    if (worker_.joinable()) worker_.join();
}

AnalysisJob AnalysisQueue::enqueue(const std::string& project_id) {
    const std::scoped_lock lock(mutex_);
    const auto pending = std::ranges::find_if(jobs_, [&](const AnalysisJob& item) {
        return item.project_id == project_id && !finished(item);
    });
    if (pending != jobs_.end()) return *pending;
    AnalysisJob added;
    added.id = "analysis-" + std::to_string(++sequence_) + "-" + std::to_string(now_());
    added.project_id = project_id;
    added.enqueued_at = timestamp();
    // Node starts draining before it can answer another request.
    draining_ = true;
    if (!worker_.joinable())
        worker_ = std::jthread([this](const std::stop_token& stop) { drain(stop); });
    jobs_.push_back(added);
    wake_.notify_one();
    return added;
}

std::vector<AnalysisJob> AnalysisQueue::jobs() const {
    const std::scoped_lock lock(mutex_);
    return jobs_;
}

bool AnalysisQueue::active() const {
    const std::scoped_lock lock(mutex_);
    return draining_;
}

void AnalysisQueue::drain(const std::stop_token& stop) {
    std::unique_lock lock(mutex_);
    const auto next = [this] {
        return std::ranges::find(jobs_, State::Queued, &AnalysisJob::state);
    };
    while (wake_.wait(lock, stop, [&] { return next() != jobs_.end(); })) {
        if (stop.stop_requested()) return;
        auto& started = *next();
        started.state = State::Running;
        started.started_at = timestamp();
        started.phase = "starting";
        const auto id = started.id;
        const auto project_id = started.project_id;
        lock.unlock();
        run(id, project_id);
        lock.lock();
        trim_history();
        draining_ = next() != jobs_.end();
    }
}

void AnalysisQueue::run(const std::string& id, const std::string& project_id) {
    const auto set_phase = [&](std::string_view phase) {
        const std::scoped_lock lock(mutex_);
        job(id).phase = std::string{phase};
    };
    Expected<AnalysisJobResult, std::string> outcome = AnalysisJobResult{};
    try {
        outcome = runner_(project_id, set_phase);
    } catch (const std::exception& error) {
        outcome = Unexpected{std::string{error.what()}};
    }
    const std::scoped_lock lock(mutex_);
    auto& ended = job(id);
    ended.state = outcome ? State::Done : State::Failed;
    if (outcome)
        ended.result = *outcome;
    else
        ended.error = outcome.error();
    ended.phase.reset();
    ended.finished_at = timestamp();
}

void AnalysisQueue::trim_history() {
    auto excess =
        std::ranges::count_if(jobs_, finished) - static_cast<std::ptrdiff_t>(kHistoryLimit);
    std::erase_if(jobs_,
                  [&excess](const AnalysisJob& item) { return finished(item) && excess-- > 0; });
}

AnalysisJob& AnalysisQueue::job(std::string_view id) {
    const auto found = std::ranges::find(jobs_, id, &AnalysisJob::id);
    if (found == jobs_.end()) throw std::logic_error("unknown analysis job");
    return *found;
}

std::string AnalysisQueue::timestamp() const {
    using namespace std::chrono;
    const sys_time<milliseconds> time{milliseconds{now_()}};
    const auto day = floor<days>(time);
    const year_month_day date{day};
    const hh_mm_ss clock{time - day};
    return padded(static_cast<int>(date.year()), 4) + "-" +
           padded(static_cast<unsigned>(date.month()), 2) + "-" +
           padded(static_cast<unsigned>(date.day()), 2) + "T" + padded(clock.hours().count(), 2) +
           ":" + padded(clock.minutes().count(), 2) + ":" + padded(clock.seconds().count(), 2) +
           "." + padded(clock.subseconds().count(), 3) + "Z";
}

} // namespace anatomia::project
