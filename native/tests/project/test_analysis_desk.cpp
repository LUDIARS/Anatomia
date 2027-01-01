// Domain: static-anatomy
#include "fs/test_tree.hpp"
#include "project/analysis_desk.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/test/check.hpp>

#include <atomic>
#include <chrono>
#include <future>
#include <memory>
#include <string>
#include <vector>

namespace anatomia::project {
namespace {
using namespace std::chrono_literals;
using Kind = DeskProblem::Kind;

struct Projects {
    fs::test::TestTree tree;
    AnalysisDeskOptions options;

    Projects() { options.manager.home_dir = lapilli::fs::to_utf8(tree.file("home")); }
    std::string add(const std::string& name, int files = 1) {
        for (int i = 0; i < files; ++i)
            tree.write(name + "/part" + std::to_string(i) + ".ts",
                       "export function " + name + std::to_string(i) + "() { return " +
                           std::to_string(i) + "; }\n");
        auto manager = ProjectManager::load(options.manager);
        ProjectInput input;
        input.name = name;
        input.root_path = lapilli::fs::to_utf8(tree.file(name));
        const auto project = manager->add_project(input);
        LAPILLI_CHECK(project);
        return project->id;
    }
};

struct Request {
    std::shared_ptr<std::promise<DeskResult>> promise =
        std::make_shared<std::promise<DeskResult>>();
    std::shared_ptr<std::atomic<int>> starts = std::make_shared<std::atomic<int>>(0);
    std::future<DeskResult> result = promise->get_future();
    AnalysisDesk::Ticket ticket = 0;

    Request(AnalysisDesk& desk, const std::string& project) {
        ticket = desk.request(
            project, {.started = [starts = starts] { ++*starts; },
                      .finished = [promise = promise](
                                      const DeskResult& value) { promise->set_value(value); }});
    }
    DeskResult get() {
        LAPILLI_CHECK_EQ(result.wait_for(30s), std::future_status::ready);
        return result.get();
    }
};
} // namespace

LAPILLI_TEST("requests that arrive together share one analysis, and the same content is reused") {
    Projects projects;
    const auto busy = projects.add("busy", 40);
    const auto shared = projects.add("shared");
    projects.options.workers = 1;
    AnalysisDesk desk(projects.options);
    Request first(desk, busy);
    std::vector<std::unique_ptr<Request>> together;
    for (int i = 0; i < 5; ++i) together.push_back(std::make_unique<Request>(desk, shared));
    LAPILLI_CHECK(first.get());
    const auto one = together.front()->get();
    LAPILLI_CHECK(one && !(*one)->cache_hit);
    LAPILLI_CHECK_EQ((*one)->context->functions.size(), 1U);
    LAPILLI_CHECK(!(*one)->fingerprint.empty());
    for (std::size_t i = 1; i < together.size(); ++i) {
        const auto other = together[i]->get();
        LAPILLI_CHECK(other && *other == *one);
    }
    for (const auto& request : together) LAPILLI_CHECK_EQ(request->starts->load(), 1);

    const auto again = Request(desk, shared).get();
    LAPILLI_CHECK(again && (*again)->cache_hit);
    LAPILLI_CHECK_EQ((*again)->fingerprint, (*one)->fingerprint);
    LAPILLI_CHECK((*again)->context == (*one)->context);

    projects.tree.write("shared/more.ts", "export function more() { return 1; }\n");
    const auto changed = Request(desk, shared).get();
    LAPILLI_CHECK(changed && !(*changed)->cache_hit);
    LAPILLI_CHECK_EQ((*changed)->context->functions.size(), 2U);
    LAPILLI_CHECK((*changed)->fingerprint != (*one)->fingerprint);
}

LAPILLI_TEST("a missing registration and a missing directory are told apart from a failure") {
    Projects projects;
    const auto gone = projects.add("gone");
    AnalysisDesk desk(projects.options);
    const auto unknown = Request(desk, "never-registered").get();
    LAPILLI_CHECK(!unknown && unknown.error().kind == Kind::UnknownProject);
    LAPILLI_CHECK(!desk.find("never-registered"));
    LAPILLI_CHECK(desk.find(gone));
    std::filesystem::remove_all(projects.tree.file("gone"));
    const auto unreadable = Request(desk, gone).get();
    LAPILLI_CHECK(!unreadable && unreadable.error().kind == Kind::SourceUnreadable);
    // A project registered while the desk runs is found.
    const auto late = projects.add("late");
    LAPILLI_CHECK(Request(desk, late).get());
}

LAPILLI_TEST("the limit frees the waiters and the late result serves the next request") {
    Projects projects;
    const auto slow = projects.add("slow");
    projects.options.limit = 500ms;
    AnalysisDesk desk(projects.options);
    std::promise<DeskResult> promise;
    const std::shared_future<DeskResult> late = promise.get_future().share();
    // Hold the turn until its limit has passed.
    (void)desk.request(
        slow, {.started = [&late] { late.wait(); },
               .finished = [&promise](const DeskResult& result) { promise.set_value(result); }});
    LAPILLI_CHECK_EQ(late.wait_for(30s), std::future_status::ready);
    const auto& result = late.get();
    LAPILLI_CHECK(!result && result.error().kind == Kind::TimeLimit);
    const auto next = Request(desk, slow).get();
    LAPILLI_CHECK(next && (*next)->cache_hit);
}

LAPILLI_TEST("a withdrawn request is not answered and its analysis is dropped before its turn") {
    Projects projects;
    const auto busy = projects.add("busy", 40);
    const auto other = projects.add("other");
    projects.options.workers = 1;
    AnalysisDesk desk(projects.options);
    Request first(desk, busy);
    Request dropped(desk, other);
    desk.withdraw(dropped.ticket);
    LAPILLI_CHECK(first.get());
    LAPILLI_CHECK(Request(desk, busy).get());
    LAPILLI_CHECK_EQ(dropped.starts->load(), 0);
    LAPILLI_CHECK_EQ(dropped.result.wait_for(0s), std::future_status::timeout);
}

LAPILLI_TEST("the least recently used analyses leave the memory first") {
    Projects projects;
    const auto a = projects.add("alpha");
    const auto b = projects.add("beta");
    projects.options.kept = 1;
    AnalysisDesk desk(projects.options);
    LAPILLI_CHECK(Request(desk, a).get());
    LAPILLI_CHECK(Request(desk, b).get());
    const auto kept = Request(desk, b).get();
    LAPILLI_CHECK(kept && (*kept)->cache_hit);
    const auto evicted = Request(desk, a).get();
    LAPILLI_CHECK(evicted && !(*evicted)->cache_hit);
}

} // namespace anatomia::project
