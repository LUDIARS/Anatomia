// Domain: delivery-surface
#include "operations.hpp"
#include "service/contract.hpp"

#include <portus/service_frame.hpp>

#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {
using namespace anatomia::service;
using namespace anatomia::service::test;
using portus::ChainState;
using portus::UnitStatus;

constexpr auto kNumber = OperationNumber::DomainMapRead;
constexpr auto kOperation = static_cast<std::uint16_t>(kNumber);
constexpr int kChainBusy = static_cast<int>(portus::ChainError::busy);

// One operation whose body the test writes.
struct Workshop : Bench {
    explicit Workshop(Jobs::Body body, std::size_t max_jobs = 3)
        : Bench({.number = kNumber,
                 .name = "bench",
                 .units = 2,
                 .depth = 2,
                 .per_project = 2,
                 .callers = {"praeforma"},
                 .prepare =
                     [body = std::move(body)](Arguments& arguments) {
                         return Prepared{.project = arguments.project(), .body = body};
                     }},
                max_jobs) {}

    [[nodiscard]] celeritas::ChainRequest about(const std::string& project) const {
        return request(kOperation, Json::object({{"project", project}}));
    }
    [[nodiscard]] std::unique_ptr<Call> call(const std::string& project) const {
        return std::make_unique<Call>(caller->peer(), about(project));
    }
};

// Holds bodies until the test lets go or the chain stops.
class Gate {
public:
    void pass(const std::stop_token& stop) {
        std::unique_lock lock(mutex_);
        changed_.wait(lock, stop, [this] { return open_; });
    }
    void open() {
        const std::lock_guard lock(mutex_);
        open_ = true;
        changed_.notify_all();
    }

private:
    std::mutex mutex_;
    std::condition_variable_any changed_;
    bool open_ = false;
};
} // namespace

LAPILLI_TEST("the most jobs of a project and of the process hold, and a repeat still joins") {
    Gate gate;
    Workshop bench([&gate](Job& job) {
        gate.pass(job.stop());
        job.finish(Json::object({{"done", true}}));
    });
    const auto first = bench.about("p");
    Call one(bench.caller->peer(), first);
    const auto two = bench.call("p");
    LAPILLI_CHECK(eventually([&] { return bench.jobs.active() == 2; }));
    LAPILLI_CHECK_EQ(bench.call("p")->wait().code(), kChainBusy);
    Call again(bench.caller->peer(), first);
    const auto other = bench.call("q");
    LAPILLI_CHECK(eventually([&] { return bench.jobs.active() == 3; }));
    LAPILLI_CHECK_EQ(bench.call("r")->wait().code(), kChainBusy);
    gate.open();
    for (auto* call : {&one, two.get(), &again, other.get()})
        LAPILLI_CHECK_EQ(call->wait().state, ChainState::succeeded);
    LAPILLI_CHECK(eventually([&] { return bench.jobs.active() == 0; }));
}

LAPILLI_TEST("concurrent calls respect the per-project and global limits") {
    Gate gate;
    Workshop bench(
        [&gate](Job& job) {
            gate.pass(job.stop());
            job.finish(Json::object({{"done", true}}));
        },
        32);
    std::vector<std::unique_ptr<Call>> calls;
    for (int i = 0; i < 4; ++i) calls.push_back(bench.call("same"));
    LAPILLI_CHECK(eventually([&] { return bench.jobs.active() == 2; }));
    for (int i = 0; i < 36; ++i) calls.push_back(bench.call("other-" + std::to_string(i)));
    LAPILLI_CHECK(eventually([&] { return bench.jobs.active() == 32; }));
    for (const auto& call : calls)
        LAPILLI_CHECK(eventually([&] { return call->answered.load() || call->finished.load(); }));
    LAPILLI_CHECK_EQ(bench.jobs.active(), 32U);
    gate.open();
    std::size_t succeeded = 0;
    std::size_t refused = 0;
    for (const auto& call : calls) {
        const auto out = call->wait();
        if (out.state == ChainState::succeeded)
            ++succeeded;
        else if (out.code() == kChainBusy)
            ++refused;
    }
    LAPILLI_CHECK_EQ(succeeded, 32U);
    LAPILLI_CHECK_EQ(refused, 8U);
}

LAPILLI_TEST("operation contract version 1 runs over SFPC v4") {
    static_assert(portus::kServiceAlpn == "ludiars-service/4");
    static_assert(kContractVersion == 1);
    Workshop bench([](Job& job) { job.finish(Json::object({{"done", true}})); });
    auto wrong = bench.about("p");
    wrong.contract_version = 4;
    LAPILLI_CHECK_EQ(Call(bench.caller->peer(), std::move(wrong)).wait().code(),
                     static_cast<int>(ServiceError::VersionUnsupported));
    LAPILLI_CHECK_EQ(bench.call("p")->wait().state, ChainState::succeeded);
}

LAPILLI_TEST("a cancelled chain ends as cancelled and its body stops") {
    Gate gate;
    Workshop bench([&gate](Job& job) {
        const auto unit = job.add(job.root(), {.name = "work"});
        LAPILLI_CHECK(job.start(unit));
        gate.pass(job.stop());
        LAPILLI_CHECK(job.stop().stop_requested());
    });
    const auto call = bench.call("p");
    LAPILLI_CHECK(eventually([&] { return call->answered.load(); }));
    call->cancel();
    const auto out = call->wait();
    LAPILLI_CHECK_EQ(out.state, ChainState::cancelled);
    LAPILLI_CHECK_EQ(out.unit("work").status, UnitStatus::cancelled);
    LAPILLI_CHECK(eventually([&] { return bench.jobs.active() == 0; }));
}

LAPILLI_TEST("a body that breaks tells nothing but that it broke") {
    Workshop bench([](Job& job) {
        const auto unit = job.add(job.root(), {.name = "work"});
        LAPILLI_CHECK(job.start(unit));
        throw std::runtime_error("/a/path/of/this/machine");
    });
    const auto out = bench.call("p")->wait();
    LAPILLI_CHECK_EQ(out.state, ChainState::failed);
    LAPILLI_CHECK_EQ(out.failure("work"), "internal");
}

LAPILLI_TEST(
    "a result over the size of a unit fails the unit, and an optional one spares the rest") {
    Workshop bench([](Job& job) {
        const auto wide = job.add(job.root(), {.name = "part", .key = "1", .required = false});
        LAPILLI_CHECK(job.start(wide));
        job.succeed(wide, Json::object({{"wide", std::string(300'000, 'x')}}));
        const auto next = job.add(job.root(), {.name = "part", .key = "2"});
        LAPILLI_CHECK(job.start(next));
        job.publish(next, Json::object({{"n", 1}}));
        job.succeed(next);
        job.finish(Json::object({{"done", true}}));
    });
    const auto out = bench.call("p")->wait();
    LAPILLI_CHECK_EQ(out.state, ChainState::succeeded);
    LAPILLI_CHECK_EQ(out.failure("part:1"), "result-too-large");
    LAPILLI_CHECK_EQ(out.result("part:2").at("n").as_number(), 1.0);
}

LAPILLI_TEST("a value that a chain cannot carry ends the chain as failed") {
    Workshop bench([](Job& job) { job.finish(Json("no map")); });
    LAPILLI_CHECK_EQ(bench.call("p")->wait().state, ChainState::failed);
}
