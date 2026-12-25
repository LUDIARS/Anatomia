#pragma once

#include <lapilli/json.hpp>

#include <chrono>
#include <concepts>
#include <exception>
#include <functional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

namespace anatomia::obs {

// Console capture is optional for commands that reserve stdout for machine-readable output.
struct InitVestigiumOptions {
    bool capture_console = true;
};

using VgLevel = std::string;
// Initialize the daily JSONL destination once, honoring the test and disable flags.
void init_vestigium(InitVestigiumOptions options = InitVestigiumOptions{}) noexcept;
// Report whether a writer is available for the next event.
[[nodiscard]] bool vg_enabled() noexcept;
// Wait for any active write to finish and release the current destination.
void vg_shutdown() noexcept;
// Log a message with optional, non-sensitive metadata. Logging failures stay local.
void vg_write(std::string_view level, std::string_view msg,
              const lapilli::Json& ctx = nullptr) noexcept;
// Mirror a console call to the configured log while preserving its output stream.
void vg_console(std::string_view method, std::string_view msg) noexcept;
// Record the kind and message of a fatal failure alongside the supplied context.
void vg_crash(std::string_view kind, const lapilli::Json& reason,
              const lapilli::Json& ctx = nullptr) noexcept;
// Attach the native termination logger once outside test processes.
void install_crash_logging();
// Summarize optional logger failures in a single line for CLI stderr.
[[nodiscard]] std::string vestigium_disabled_notice(std::string_view raw);
// Attribute known filesystem errors only to paths within the configured log directory.
[[nodiscard]] bool is_vg_log_write_failure(const lapilli::Json& error, std::string_view logs_dir);

namespace detail {
// Record the start of a timed operation with its original context.
void start_span(std::string_view name, const lapilli::Json& ctx) noexcept;
// Record elapsed time on normal return or attach it to the fatal diagnostic.
void finish_span(std::string_view name, const lapilli::Json& ctx,
                 std::chrono::system_clock::time_point start, std::exception_ptr error) noexcept;
} // namespace detail

// Observe one operation while preserving its return value or original exception.
template <class Fn>
    requires std::invocable<Fn>
std::invoke_result_t<Fn> with_vg_span(std::string_view name, const lapilli::Json& ctx, Fn&& fn) {
    const auto start = std::chrono::system_clock::now();
    detail::start_span(name, ctx);
    try {
        if constexpr (std::is_void_v<std::invoke_result_t<Fn>>) {
            std::invoke(std::forward<Fn>(fn));
            detail::finish_span(name, ctx, start, nullptr);
        } else {
            decltype(auto) result = std::invoke(std::forward<Fn>(fn));
            detail::finish_span(name, ctx, start, nullptr);
            return result;
        }
    } catch (...) {
        detail::finish_span(name, ctx, start, std::current_exception());
        throw;
    }
}
} // namespace anatomia::obs
