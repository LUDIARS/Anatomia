#include "common/external_wait.hpp"
#include "core/analyze.hpp"
#include "web/routes/app.hpp"
#include "web/server.hpp"
#include "web/test_suggestions.hpp"
#include "web/workers.hpp"

#include <lapilli/http/client.hpp>
#include <lapilli/test/check.hpp>

#include <atomic>
#include <chrono>
#include <future>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

namespace {
namespace web = anatomia::web;
using namespace std::chrono_literals;

lapilli::http::ClientResponse get(const std::string& url) {
    lapilli::http::ClientRequest request;
    request.url = url;
    request.timeout = 5s;
    return lapilli::http::fetch(request);
}
} // namespace

LAPILLI_TEST("a serving lock is free exactly while its thread waits") {
    std::mutex mutex;
    const auto is_free = [&mutex] {
        return std::async(std::launch::async,
                          [&mutex] {
                              const std::unique_lock lock(mutex, std::try_to_lock);
                              return lock.owns_lock();
                          })
            .get();
    };
    {
        const anatomia::ExternalWait unrelated;
        const anatomia::ServingLock serving(mutex);
        LAPILLI_CHECK(!is_free());
        {
            const anatomia::ExternalWait wait;
            LAPILLI_CHECK(is_free());
            const anatomia::ExternalWait nested;
            LAPILLI_CHECK(is_free());
        }
        LAPILLI_CHECK(!is_free());
        const anatomia::ExternalWait again;
        LAPILLI_CHECK(is_free());
    }
    LAPILLI_CHECK(is_free());
}

LAPILLI_TEST("another request is answered while one waits for Augur") {
    std::promise<void> entered;
    std::promise<void> release;
    web::App app{web::ContextSource(std::make_shared<anatomia::core::AnalysisContext>())};
    app.state<web::TestSuggestionState>().runner = [&](const std::string&, const lapilli::Json&) {
        const anatomia::ExternalWait wait;
        entered.set_value();
        release.get_future().wait();
        return anatomia::augur::PlanResult{true, "{}", "", 0};
    };
    std::promise<std::uint16_t> ready;
    web::WebServerOptions options;
    options.port = 0;
    options.idle_ms = 1500;
    options.app = &app;
    options.on_listening = [&ready](std::uint16_t port) { ready.set_value(port); };
    auto running = std::async(std::launch::async, [&] { return web::start_server(options); });
    const auto base = "http://127.0.0.1:" + std::to_string(ready.get_future().get());
    const auto id = app.source().projects().front().id;
    auto slow = std::async(std::launch::async, [&] {
        lapilli::http::ClientRequest request;
        request.method = "POST";
        request.url = base + "/api/projects/" + id + "/test-suggestions";
        request.body = R"({"objective":{"kind":"new_feature","description":"d"}})";
        request.timeout = 10s;
        return lapilli::http::fetch(request);
    });
    const auto reached = entered.get_future().wait_for(5s);
    // This route takes the gate which the waiting request has given up.
    const auto other = get(base + "/api/projects");
    const auto still_waiting = slow.wait_for(0s);
    release.set_value();
    LAPILLI_CHECK_EQ(reached, std::future_status::ready);
    LAPILLI_CHECK_EQ(other.status, 200);
    LAPILLI_CHECK_EQ(still_waiting, std::future_status::timeout);
    LAPILLI_CHECK_EQ(slow.get().status, 200);
    LAPILLI_CHECK(running.get().has_value());
}

LAPILLI_TEST("workers take turns at the limit and report a task that does not end") {
    std::atomic<int> active = 0;
    std::atomic<int> most = 0;
    std::atomic<int> done = 0;
    {
        web::Workers workers{3};
        for (int i = 0; i < 20; ++i)
            workers.submit([&] {
                const int now = ++active;
                for (int seen = most; seen < now && !most.compare_exchange_weak(seen, now);) {}
                std::this_thread::sleep_for(1ms);
                --active;
                ++done;
            });
        while (done < 20) std::this_thread::sleep_for(1ms);
        LAPILLI_CHECK(workers.drain(5s));
    }
    LAPILLI_CHECK(most <= 3);
    std::promise<void> release;
    web::Workers stuck{1};
    std::promise<void> started;
    stuck.submit([&] {
        started.set_value();
        release.get_future().wait();
    });
    started.get_future().wait();
    const bool settled = stuck.drain(10ms);
    release.set_value();
    LAPILLI_CHECK(!settled);
}
