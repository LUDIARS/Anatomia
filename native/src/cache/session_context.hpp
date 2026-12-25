#pragma once
#include <lapilli/text.hpp>

#include <concepts>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace anatomia::cache {
namespace detail {
// The scope follows synchronous callbacks. Capture current_session() explicitly
// at task submission and restore with run_with_session on a different worker.
class SessionScope {
public:
    // Restore the previous session on both normal return and stack unwinding.
    explicit SessionScope(std::optional<std::string_view> session);
    ~SessionScope();
    SessionScope(const SessionScope&) = delete;
    SessionScope& operator=(const SessionScope&) = delete;

private:
    std::optional<std::string> previous_;
};
} // namespace detail

// Return the innermost nonblank session of the current task.
[[nodiscard]] std::optional<std::string> current_session();

template <class Fn>
    requires std::invocable<Fn>
decltype(auto) run_with_session(std::optional<std::string_view> session, Fn&& fn) {
    const detail::SessionScope scope(session);
    return std::invoke(std::forward<Fn>(fn));
}
} // namespace anatomia::cache
