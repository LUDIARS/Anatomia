#pragma once

#include <algorithm>
#include <concepts>
#include <functional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

namespace anatomia::obs {

inline constexpr std::string_view kRequestEvent = "anatomia request completed";
using RequestTransport = std::string;

// Completed-call metadata. Arguments, response bodies and credentials stay with the handler.
struct RequestEvent {
    RequestTransport transport;
    std::string operation;
    std::string caller;
    int status = 500;
    double duration_ms = 0;
};

// Lowercase a valid client identifier and group all other labels under unknown.
[[nodiscard]] std::string caller_label(std::string_view value = std::string_view{});
// Read the optional ANATOMIA_CALLER value for the current invocation.
[[nodiscard]] std::string caller_from_env();
// Emit one completed-call event to the service log when observation is enabled.
void record_request(const RequestEvent& event) noexcept;

namespace detail {
// Measure elapsed time independently of wall-clock corrections.
[[nodiscard]] double monotonic_ms() noexcept;
// Default classification for handlers whose normal return signals success.
struct SuccessStatus {
    int operator()(const auto&...) const noexcept { return 200; }
};
} // namespace detail

// Only transport metadata crosses this boundary. A failed handler is rethrown
// unchanged, including when the optional instrumentation also fails.
template <class Run, class StatusOf = detail::SuccessStatus, class Emit = decltype(&record_request),
          class Now = decltype(&detail::monotonic_ms)>
    requires std::invocable<Run>
std::invoke_result_t<Run> observe_request(std::string_view transport, std::string_view operation,
                                          Run&& run, std::string_view caller = caller_from_env(),
                                          StatusOf status_of = StatusOf{},
                                          Emit emit = record_request,
                                          Now now = detail::monotonic_ms) {
    const double start = std::invoke(now);
    int status = 500;
    bool completed = false;
    const auto finish = [&]() noexcept {
        if (completed) return;
        completed = true;
        try {
            std::invoke(emit, RequestEvent{std::string{transport}, std::string{operation},
                                           caller_label(caller), status,
                                           std::max(0.0, std::invoke(now) - start)});
        } catch (...) {
            return;
        }
    };
    try {
        if constexpr (std::is_void_v<std::invoke_result_t<Run>>) {
            std::invoke(std::forward<Run>(run));
            status = std::invoke(status_of);
            finish();
        } else {
            decltype(auto) result = std::invoke(std::forward<Run>(run));
            status = std::invoke(status_of, result);
            finish();
            return result;
        }
    } catch (...) {
        finish();
        throw;
    }
}

// The returned adapter borrows its receiver; only lvalues can be wrapped.
// The caller supplies the registered tool name and its member function.
template <class Handlers>
[[nodiscard]] auto observe_tool_handlers(Handlers& handlers) {
    return [&handlers](std::string_view name, auto method, auto&&... args) -> decltype(auto) {
        return observe_request("mcp", name, [&]() -> decltype(auto) {
            return std::invoke(method, handlers, std::forward<decltype(args)>(args)...);
        });
    };
}

} // namespace anatomia::obs
