// Domain: static-anatomy
// @spec 共通の単位 `analysis`
#include "project/analysis_desk.hpp"

#include "project/cache.hpp"
#include "project/store.hpp"

#include <lapilli/fs.hpp>

#include <algorithm>
#include <condition_variable>
#include <deque>
#include <filesystem>
#include <map>
#include <mutex>
#include <stop_token>
#include <thread>
#include <utility>
#include <vector>

namespace anatomia::project {
namespace {
using Clock = std::chrono::steady_clock;
using Kind = DeskProblem::Kind;

Unexpected<DeskProblem> problem(Kind kind, std::string message) {
    return Unexpected(DeskProblem{.kind = kind, .message = std::move(message)});
}

struct Waiter {
    AnalysisDesk::Ticket ticket = 0;
    AnalysisDesk::Events events;
};

// One analysis of one project and everyone who waits for it.
struct Turn {
    std::string project_id;
    std::vector<Waiter> waiters;
    std::optional<Clock::time_point> deadline;
};

// The analyses of one project follow each other, so they can use one manager and its cache.
struct Lane {
    std::unique_ptr<ProjectManager> manager;
    std::uint64_t used = 0;
};

void report(const std::vector<Waiter>& waiters, const DeskResult& result) {
    for (const auto& waiter : waiters)
        if (waiter.events.finished) waiter.events.finished(result);
}

// The fingerprint under which the manager stored this context. The content may have changed
// between the look at the cache and the analysis.
std::string stored_fingerprint(ProjectManager& manager, const std::string& id,
                               const ProjectManager::Context& context, std::string fallback) {
    const auto snapshot = manager.cache().read_snapshot(id);
    if (snapshot && manager.cache().get_if_fresh(id, snapshot->fingerprint) == context)
        return snapshot->fingerprint;
    return fallback;
}
} // namespace

struct AnalysisDesk::State {
    const AnalysisDeskOptions options;
    std::mutex mutex;
    std::condition_variable_any work;
    std::condition_variable_any timing;
    std::deque<std::shared_ptr<Turn>> queue;
    std::map<std::string, std::shared_ptr<Turn>> running;
    std::map<std::string, Lane> lanes;
    // Of the projects in the lanes and of the running ones.
    std::map<std::string, std::shared_ptr<const DeskAnalysis>> latest;
    Ticket next_ticket = 1;
    std::uint64_t uses = 0;
    // Turns begun so far. Tells the clock to look at the deadlines again.
    std::uint64_t turns = 0;
    // Discovering the spec directories rewrites the registry file.
    std::mutex registry;
    std::vector<std::jthread> workers;
    std::jthread clock;

    explicit State(AnalysisDeskOptions settings) : options(std::move(settings)) {
        for (std::size_t i = 0; i < std::max<std::size_t>(1, options.workers); ++i)
            workers.emplace_back([this](const std::stop_token& stop) { serve(stop); });
        clock = std::jthread([this](const std::stop_token& stop) { watch(stop); });
    }

    // The first project in the queue that is not being analyzed.
    std::shared_ptr<Turn> take_turn() {
        const auto found = std::ranges::find_if(
            queue, [this](const auto& turn) { return !running.contains(turn->project_id); });
        if (found == queue.end()) return nullptr;
        auto turn = *found;
        queue.erase(found);
        turn->deadline = Clock::now() + options.limit;
        running.emplace(turn->project_id, turn);
        return turn;
    }

    void serve(const std::stop_token& stop) {
        while (!stop.stop_requested()) {
            std::shared_ptr<Turn> turn;
            std::vector<Waiter> waiters;
            Lane lane;
            {
                std::unique_lock lock(mutex);
                work.wait(lock, stop, [&] { return (turn = take_turn()) != nullptr; });
                if (!turn || stop.stop_requested()) return;
                waiters = turn->waiters;
                if (const auto kept = lanes.find(turn->project_id); kept != lanes.end())
                    lane = std::move(kept->second);
                ++turns;
                timing.notify_all();
            }
            for (const auto& waiter : waiters)
                if (waiter.events.started) waiter.events.started();
            const auto result = run(turn->project_id, lane);
            {
                const std::lock_guard lock(mutex);
                waiters = std::exchange(turn->waiters, {});
                running.erase(turn->project_id);
                if (result) latest.insert_or_assign(turn->project_id, *result);
                keep(turn->project_id, std::move(lane));
                work.notify_all();
            }
            report(waiters, result);
        }
    }

    void keep(const std::string& id, Lane lane) {
        if (lane.manager) {
            lane.used = ++uses;
            lanes.insert_or_assign(id, std::move(lane));
        } else {
            lanes.erase(id);
        }
        while (lanes.size() > options.kept) {
            lanes.erase(std::ranges::min_element(
                lanes, {}, [](const auto& entry) { return entry.second.used; }));
        }
        std::erase_if(latest, [this](const auto& entry) {
            return !lanes.contains(entry.first) && !running.contains(entry.first);
        });
    }

    // Free the waiters at the limit. The analysis goes on and its result serves the next request.
    void watch(const std::stop_token& stop) {
        std::unique_lock lock(mutex);
        while (!stop.stop_requested()) {
            const auto now = Clock::now();
            auto next = now + std::chrono::hours(1);
            std::vector<Waiter> late;
            for (const auto& [id, turn] : running) {
                if (turn->waiters.empty() || !turn->deadline) continue;
                if (*turn->deadline > now) {
                    next = std::min(next, *turn->deadline);
                    continue;
                }
                std::ranges::move(std::exchange(turn->waiters, {}), std::back_inserter(late));
            }
            if (!late.empty()) {
                lock.unlock();
                report(late, problem(Kind::TimeLimit, "the analysis takes too long"));
                lock.lock();
                continue;
            }
            timing.wait_until(lock, stop, next, [this, seen = turns] { return turns != seen; });
        }
    }

    DeskResult run(const std::string& id, Lane& lane) {
        try {
            return analyze(id, lane);
        } catch (const std::exception& error) {
            lane.manager.reset();
            return problem(Kind::Failed, error.what());
        }
    }

    DeskResult analyze(const std::string& id, Lane& lane) {
        {
            const std::lock_guard lock(registry);
            auto projects = load_registry(options.manager.home_dir);
            if (!projects) return problem(Kind::Failed, projects.error().message);
            const auto project = projects->get(id);
            if (!project) return problem(Kind::UnknownProject, "not registered");
            std::error_code error;
            if (!std::filesystem::is_directory(lapilli::fs::from_utf8(project->root_path), error))
                return problem(Kind::SourceUnreadable, "not a directory: " + project->root_path);
            if (lane.manager)
                lane.manager->registry() = std::move(*projects);
            else
                lane.manager =
                    std::make_unique<ProjectManager>(std::move(*projects), options.manager);
            if (const auto specs = lane.manager->ensure_spec_config(id); !specs)
                return problem(Kind::Failed, specs.error().message);
        }
        auto& manager = *lane.manager;
        auto stamp = manager.fingerprint(id);
        if (!stamp) return problem(Kind::SourceUnreadable, stamp.error().message);
        DeskAnalysis out;
        out.context = manager.cache().get_if_fresh(id, *stamp);
        out.cache_hit = out.context != nullptr;
        if (out.cache_hit) {
            out.fingerprint = *stamp;
        } else {
            auto context = manager.get_context(id);
            if (!context) return problem(Kind::Failed, context.error().message);
            out.context = std::move(*context);
            out.fingerprint = stored_fingerprint(manager, id, out.context, *stamp);
        }
        return std::shared_ptr<const DeskAnalysis>(std::make_shared<DeskAnalysis>(std::move(out)));
    }
};

AnalysisDesk::AnalysisDesk(AnalysisDeskOptions options)
    : state_(std::make_unique<State>(std::move(options))) {}
AnalysisDesk::~AnalysisDesk() = default;

std::optional<Project> AnalysisDesk::find(std::string_view id) const {
    const auto projects = load_registry(state_->options.manager.home_dir);
    return projects ? projects->get(id) : std::nullopt;
}

std::optional<AnalysisDesk::Latest> AnalysisDesk::latest(const std::string& project_id) const {
    Latest out;
    {
        const std::lock_guard lock(state_->mutex);
        const auto found = state_->latest.find(project_id);
        if (found == state_->latest.end()) return std::nullopt;
        out.analysis = found->second;
    }
    // The manager of the lane may be busy with an analysis, so another one reads the content.
    auto projects = load_registry(state_->options.manager.home_dir);
    if (!projects) return std::nullopt;
    ProjectManager manager(std::move(*projects), state_->options.manager);
    const auto stamp = manager.fingerprint(project_id);
    out.stale = !stamp || *stamp != out.analysis->fingerprint;
    return out;
}

AnalysisDesk::Ticket AnalysisDesk::request(const std::string& project_id, Events events) {
    const std::lock_guard lock(state_->mutex);
    const auto ticket = state_->next_ticket++;
    auto& queue = state_->queue;
    auto turn = std::ranges::find(queue, project_id, &Turn::project_id);
    if (turn == queue.end()) {
        queue.push_back(
            std::make_shared<Turn>(Turn{.project_id = project_id, .waiters = {}, .deadline = {}}));
        turn = std::prev(queue.end());
    }
    (*turn)->waiters.push_back({.ticket = ticket, .events = std::move(events)});
    state_->work.notify_one();
    return ticket;
}

void AnalysisDesk::withdraw(Ticket ticket) {
    const std::lock_guard lock(state_->mutex);
    const auto drop = [ticket](Turn& turn) {
        std::erase_if(turn.waiters,
                      [ticket](const Waiter& waiter) { return waiter.ticket == ticket; });
        return turn.waiters.empty();
    };
    std::erase_if(state_->queue, [&drop](const auto& turn) { return drop(*turn); });
    for (const auto& [id, turn] : state_->running) (void)drop(*turn);
}

} // namespace anatomia::project
