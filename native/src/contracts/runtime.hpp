#pragma once

#include "obs/mutex.hpp"

#include <lapilli/process.hpp>

#include <chrono>
#include <concepts>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace anatomia::contracts {

// Absent means success. A predicate may supply a reason on failure.
using Verdict = std::optional<std::string>;

// Stable identifiers for observations. Never include function arguments.
struct ContractSpec {
    std::string contract_id;
    std::string id;
    std::string where;
};

// Thread-safety: thread-safe, non-reentrant. The active file and its rollover
// share a lock. Only contract metadata and verdicts go to the log.
class ContractLog {
public:
    // Select the active log directory and JST archive retention at construction.
    explicit ContractLog(
        const lapilli::process::EnvList& env = lapilli::process::current_environment());
    // Record only fixed identifiers, phase and the optional verdict reason.
    void record(const ContractSpec& spec, std::chrono::system_clock::time_point observed_at,
                std::string_view message, std::string_view phase,
                std::string_view reason = std::string_view{}) noexcept;

private:
    void rotate(std::chrono::sys_days today) __attribute__((requires_capability(mutex_)));
    std::filesystem::path directory_;
    std::chrono::days retention_{7};
    obs::Mutex mutex_;
    std::optional<std::chrono::sys_days> confirmed_ __attribute__((guarded_by(mutex_)));
};

namespace detail {
// An omitted precondition or postcondition succeeds.
struct Pass {
    Verdict operator()(const auto&...) const { return std::nullopt; }
};
} // namespace detail

// Bind inputs at the call site. A predicate or logging failure cannot change
// either the application result or an exception raised by the operation.
template <class Fn, class Post = detail::Pass, class Pre = detail::Pass>
    requires std::invocable<Fn> && std::invocable<Pre>
std::invoke_result_t<Fn> contract(ContractLog& log, const ContractSpec& spec, Fn&& run,
                                  Post post = Post{}, Pre pre = Pre{}) {
    const auto observed_at = std::chrono::system_clock::now();
    bool violated = false;
    try {
        const auto reason = std::invoke(pre);
        if (reason && !reason->empty()) {
            violated = true;
            log.record(spec, observed_at, "contract violated", "pre", *reason);
        }
    } catch (...) {
        log.record(spec, observed_at, "contract predicate threw", "pre", "pre predicate threw");
    }
    const auto observe = [&](const auto&... result) noexcept {
        try {
            const auto reason = std::invoke(post, result...);
            if (reason && !reason->empty())
                log.record(spec, observed_at, "contract violated", "post", *reason);
            else if (!violated)
                log.record(spec, observed_at, "contract observed", "ok");
        } catch (...) {
            log.record(spec, observed_at, "contract predicate threw", "post",
                       "post predicate threw");
        }
    };
    if constexpr (std::is_void_v<std::invoke_result_t<Fn>>) {
        std::invoke(std::forward<Fn>(run));
        observe();
    } else {
        decltype(auto) result = std::invoke(std::forward<Fn>(run));
        observe(result);
        return result;
    }
}
} // namespace anatomia::contracts
