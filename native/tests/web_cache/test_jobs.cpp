#include "project/job_queue.hpp"
#include "support.hpp"

#include <chrono>
#include <latch>
#include <optional>
#include <thread>

namespace anatomia::tests::web_cache {
namespace {
using project::JobQueue;

Json encode_all(const std::vector<project::Job>& jobs) {
    auto rows = Json::array();
    for (const auto& job : jobs) rows.push_back(project::encode(job));
    return rows;
}

void wait_until_idle(const JobQueue& queue) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds{20};
    while (queue.active()) {
        LAPILLI_CHECK(std::chrono::steady_clock::now() < deadline);
        std::this_thread::sleep_for(std::chrono::milliseconds{1});
    }
}

constexpr auto kQueue = "Jobs run one after the other and report like the queue of Node";
LAPILLI_TEST(kQueue) {
    const auto data = golden("jobs.json");
    // The first job waits until the round is registered, since Node starts it only then.
    std::latch registered{1};
    std::vector<project::Job> running;
    std::optional<JobQueue> queue;
    const auto observe = [&] {
        for (const auto& job : queue->jobs())
            if (job.state == project::Job::State::Running) running.push_back(job);
    };
    queue.emplace(
        "job",
        [&](const std::string& id,
            const JobQueue::SetPhase& set_phase) -> Expected<Json, std::string> {
            registered.wait();
            if (id == "p1") observe();
            set_phase("building views");
            if (id == "p1") observe();
            const auto number = std::stoi(id.substr(1));
            if (number % 3 == 0) return Unexpected{"no such project \"" + id + "\""};
            return Json{{"views", number}, {"counts", {{"graph", number}, {"日本", 1}}}};
        },
        [now = data.at("now").get<std::int64_t>()] { return now; });
    bool first = true;
    for (const auto& row : data.at("rounds")) {
        const auto last = row.at("last").get<int>();
        auto ids = Json::array();
        for (int i = row.at("first").get<int>(); i <= last; ++i)
            ids.push_back(queue->enqueue("p" + std::to_string(i)).id);
        LAPILLI_CHECK(queue->active());
        if (first) {
            LAPILLI_CHECK_EQ(queue->enqueue("p" + std::to_string(last)).id, str(row, "again"));
            registered.count_down();
        }
        first = false;
        wait_until_idle(*queue);
        LAPILLI_CHECK_EQ(lapilli::json::stringify(ids), lapilli::json::stringify(row.at("ids")));
        LAPILLI_CHECK_EQ(lapilli::json::stringify(encode_all(queue->jobs())),
                         lapilli::json::stringify(row.at("jobs")));
    }
    LAPILLI_CHECK_EQ(lapilli::json::stringify(encode_all(running)),
                     lapilli::json::stringify(data.at("phases")));
}
} // namespace
} // namespace anatomia::tests::web_cache
