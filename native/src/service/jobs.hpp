// Domain: delivery-surface
// @spec 共通の単位 `analysis`
#pragma once

#include <celeritas/chain_service.hpp>

#include <condition_variable>
#include <cstddef>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <span>
#include <stop_token>
#include <string>
#include <thread>
#include <vector>

namespace anatomia::service {

// A unit to announce. Units of one parent run side by side unless one names the unit it waits for.
struct Step {
    std::string name;
    std::string after = {};
    // Tells units of the same name apart.
    std::string key = {};
    // Whether its failure also fails the parent.
    bool required = true;
};

// One accepted chain, moved by one body on its own thread. The tree starts with a running root.
// Every step is a no-op once the chain is over, so a body only has to return soon after it is told
// to stop.
class Job {
public:
    Job(portus::ChainKey key, celeritas::ChainService::Advance advance, std::stop_token stop);

    // Cancelled, out of time, or the process is closing.
    [[nodiscard]] const std::stop_token& stop() const noexcept { return stop_; }
    [[nodiscard]] const std::string& root() const noexcept { return key_.call; }

    // Announce a unit. Empty when it does not fit, which has then failed its parent.
    [[nodiscard]] std::string add(const std::string& parent, const Step& step);
    // How many units may still be added.
    [[nodiscard]] std::size_t room();
    // False when the chain no longer lets the unit run.
    [[nodiscard]] bool start(const std::string& unit);
    // Give the result now although children still run.
    void publish(const std::string& unit, portus::Json result);
    void succeed(const std::string& unit, portus::Json result);
    // The unit's own part is over and it has nothing to show.
    void succeed(const std::string& unit);
    void fail(const std::string& unit, std::string kind, bool retryable);
    // End the root with its result.
    void finish(portus::Json data);

    // Close what the body left open: stopped units as cancelled, the others as failed.
    void close(bool broken) noexcept;

private:
    template <class Act>
    void advance(Act&& act);

    const portus::ChainKey key_;
    const celeritas::ChainService::Advance advance_;
    const std::stop_token stop_;
    // Units started here and not ended here, oldest first.
    std::vector<std::string> open_;
};

// The bodies of the running chains. Each has a thread, which mostly waits for an analysis.
// Thread-safety: thread-safe.
class Jobs {
public:
    using Body = std::function<void(Job& job)>;
    struct Slot {
        std::uint16_t operation = 0;
        std::string project;
        auto operator<=>(const Slot&) const = default;
    };

    explicit Jobs(std::size_t most) : most_(most) {}
    ~Jobs() { close(); }
    Jobs(const Jobs&) = delete;
    Jobs& operator=(const Jobs&) = delete;

    // Call once, before the first job.
    void attach(celeritas::ChainService::Advance advance) { advance_ = std::move(advance); }
    // Whether one more fits. A repeated request for a running chain always does.
    [[nodiscard]] bool has_room(const portus::ChainKey& key, const Slot& slot, std::size_t most);
    void run(const portus::ChainKey& key, Slot slot, Body body);
    // Tell a body to stop. Does not wait.
    void stop(const portus::ChainKey& key);
    [[nodiscard]] std::size_t active();
    // Stop every body and wait for them. No job starts afterwards.
    void close();

private:
    struct Entry {
        Slot slot;
        std::jthread thread;
    };
    void work(const portus::ChainKey& key, const Body& body, const std::stop_token& stop);

    const std::size_t most_;
    celeritas::ChainService::Advance advance_;
    std::mutex mutex_;
    std::map<portus::ChainKey, Entry> entries_;
    // Threads of finished bodies, joined by the next caller.
    std::vector<std::jthread> ended_;
    bool closed_ = false;
};

} // namespace anatomia::service
