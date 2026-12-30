// Domain: delivery-surface
// @spec 共通の単位 `analysis`
#include "service/analysis_step.hpp"

#include <condition_variable>
#include <mutex>
#include <optional>
#include <string_view>
#include <utility>

namespace anatomia::service {
namespace {
using Kind = project::DeskProblem::Kind;

// What the desk reported so far. Shared with callbacks that may outlast the wait.
struct Progress {
    std::mutex mutex;
    std::condition_variable_any changed;
    bool started = false;
    std::optional<project::DeskResult> result;
};

struct Failure {
    std::string_view kind;
    bool retryable;
};

Failure describe(Kind kind) {
    switch (kind) {
        case Kind::UnknownProject:
        case Kind::SourceUnreadable: return {"source-unreadable", false};
        case Kind::TimeLimit: return {"time-limit", true};
        case Kind::Failed: break;
    }
    return {"analysis-failed", true};
}

} // namespace

std::string revision_of(const project::DeskAnalysis& analysis) {
    return "sha256:" + analysis.fingerprint;
}

portus::Json summarize(const project::DeskAnalysis& analysis, bool cache_hit) {
    const auto& context = *analysis.context;
    return portus::Json::object({{"sourceRevision", revision_of(analysis)},
                                 {"cacheHit", cache_hit},
                                 {"files", context.files.size()},
                                 {"functions", context.functions.size()},
                                 {"partial", context.skipped && !context.skipped->empty()}});
}

Analysis analyze(Job& job, project::AnalysisDesk& desk, const std::string& project,
                 const std::string& unit) {
    const auto progress = std::make_shared<Progress>();
    const auto ticket = desk.request(project, {.started =
                                                   [progress] {
                                                       const std::lock_guard lock(progress->mutex);
                                                       progress->started = true;
                                                       progress->changed.notify_all();
                                                   },
                                               .finished =
                                                   [progress](const project::DeskResult& result) {
                                                       const std::lock_guard lock(progress->mutex);
                                                       progress->result = result;
                                                       progress->changed.notify_all();
                                                   }});
    std::optional<project::DeskResult> result;
    {
        std::unique_lock lock(progress->mutex);
        progress->changed.wait(lock, job.stop(),
                               [&] { return progress->started || progress->result; });
        lock.unlock();
        // The turn has come. Before that the unit reads as accepted.
        const bool runs = !job.stop().stop_requested() && job.start(unit);
        lock.lock();
        if (runs)
            progress->changed.wait(lock, job.stop(), [&] { return progress->result.has_value(); });
        if (runs) result = std::move(progress->result);
    }
    desk.withdraw(ticket);
    if (!result) return nullptr;
    if (!*result) {
        const auto failure = describe(result->error().kind);
        job.fail(unit, std::string(failure.kind), failure.retryable);
        return nullptr;
    }
    job.succeed(unit, summarize(***result, (**result)->cache_hit));
    return **result;
}

} // namespace anatomia::service
