#include "obs/request_usage.hpp"
#include "support.hpp"

#include <lapilli/test/check.hpp>

#include <stdexcept>

namespace obs = anatomia::obs;

constexpr auto kCliUsage = "completed CLI results have one payload-free event matching Node";
LAPILLI_TEST(kCliUsage) {
    const auto golden = obs::test::reference();
    auto events = lapilli::Json::array();
    const auto emit = [&](const obs::RequestEvent& event) {
        events.push_back({{"transport", event.transport},
                          {"operation", event.operation},
                          {"caller", event.caller},
                          {"status", event.status},
                          {"duration_ms", event.duration_ms}});
    };
    int tick = 0;
    const int code = obs::observe_request(
        "cli", "verify", [] { return 2; }, "Concordia", [](int value) { return value ? 500 : 200; },
        emit, [&] { return ++tick; });
    LAPILLI_CHECK_EQ(code, 2);
    LAPILLI_CHECK_EQ(events, golden.at("completed"));

    const std::runtime_error* original = nullptr;
    bool rethrown = false;
    try {
        obs::observe_request(
            "mcp", "where",
            [&] {
                try {
                    throw std::runtime_error("private payload");
                } catch (const std::runtime_error& error) {
                    original = &error;
                    throw;
                }
            },
            "", {}, emit);
    } catch (const std::runtime_error& error) {
        // A bare rethrow preserves the exception object; exception_ptr may copy it.
        LAPILLI_CHECK_EQ(&error, original);
        LAPILLI_CHECK_EQ(std::string_view(error.what()), "private payload");
        rethrown = true;
    }
    LAPILLI_CHECK(rethrown);
    LAPILLI_CHECK_EQ(events.size(), 2U);
    LAPILLI_CHECK_EQ(events.at(1).at("status"), 500);
    LAPILLI_CHECK(lapilli::json::stringify(events).find("private payload") == std::string::npos);
    LAPILLI_CHECK_EQ(obs::observe_request(
                         "cli", "plan", [] { return 1; }, "", {},
                         [](const auto&) { throw std::runtime_error("private payload"); }),
                     1);
}

constexpr auto kUnknownCallers =
    "unknown callers remain unknown and member invocations keep the receiver";
LAPILLI_TEST(kUnknownCallers) {
    const auto golden = obs::test::reference();
    for (const auto& item : golden.at("callers")) {
        LAPILLI_CHECK_EQ(obs::caller_label(item.at(0).get<std::string>()),
                         item.at(1).get<std::string>());
    }
    LAPILLI_CHECK_EQ(obs::caller_label(), "unknown");
    struct Handlers {
        int count = 3;
        int read(int offset) const { return count + offset; }
    };
    Handlers handlers;
    const auto call = obs::observe_tool_handlers(handlers);
    LAPILLI_CHECK_EQ(call("read", &Handlers::read, 0), 3);
    handlers.count = 5;
    LAPILLI_CHECK_EQ(call("read", &Handlers::read, 1), 6);
}

constexpr auto kBackwardsClock = "a backwards clock never yields negative duration";
LAPILLI_TEST(kBackwardsClock) {
    int tick = 2;
    obs::RequestEvent result;
    obs::observe_request(
        "http", "read", [] {}, "test", {}, [&](const auto& event) { result = event; },
        [&] { return --tick; });
    LAPILLI_CHECK_EQ(result.status, 200);
    LAPILLI_CHECK_EQ(result.duration_ms, 0);
}
