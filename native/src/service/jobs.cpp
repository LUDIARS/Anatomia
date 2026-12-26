// Domain: delivery-surface
// @spec 共通の単位 `analysis`
#include "service/jobs.hpp"

#include <algorithm>
#include <exception>
#include <utility>

namespace anatomia::service {
using portus::ChainTree;

namespace {
// End the unit after its value was offered. A value that the chain does not take is a failure,
// since a unit without its value would never end or would look complete.
void end(ChainTree& tree, const std::string& unit, portus::ChainChange taken, std::int64_t now) {
    if (taken == portus::ChainChange::ok) {
        (void)tree.finish(unit, now);
        return;
    }
    const auto* kind = taken == portus::ChainChange::too_large ? "result-too-large" : "internal";
    (void)tree.fail(unit, {.kind = kind, .retryable = false, .retry_after_ms = {}},
                    portus::UnitEffect::none, now);
}
} // namespace

Job::Job(portus::ChainKey key, celeritas::ChainService::Advance advance, std::stop_token stop)
    : key_(std::move(key)), advance_(std::move(advance)), stop_(std::move(stop)), open_{key_.call} {
    advance_(key_, [this](ChainTree& tree, std::int64_t now) { (void)tree.start(root(), now); });
}

template <class Act>
void Job::advance(Act&& act) {
    // Without the chain, its retention is over or the process is closing. Nobody would see it.
    (void)advance_(key_, std::forward<Act>(act));
}

std::string Job::add(const std::string& parent, const Step& step) {
    portus::UnitSpec unit;
    unit.name = step.name;
    unit.after = step.after;
    unit.key = step.key;
    unit.required = step.required;
    std::string out;
    advance([&](ChainTree& tree, std::int64_t now) { out = tree.add(parent, unit, now).unit; });
    return out;
}

std::size_t Job::room() {
    std::size_t out = 0;
    advance([&](const ChainTree& tree, std::int64_t) { out = tree.units_left(); });
    return out;
}

bool Job::start(const std::string& unit) {
    bool started = false;
    advance([&](ChainTree& tree, std::int64_t now) {
        started = tree.start(unit, now) == portus::ChainChange::ok;
    });
    if (started) open_.push_back(unit);
    return started;
}

void Job::publish(const std::string& unit, portus::Json result) {
    advance([&](ChainTree& tree, std::int64_t) { (void)tree.set_result(unit, std::move(result)); });
}

void Job::succeed(const std::string& unit, portus::Json result) {
    std::erase(open_, unit);
    advance([&](ChainTree& tree, std::int64_t now) {
        end(tree, unit, tree.set_result(unit, std::move(result)), now);
    });
}

void Job::succeed(const std::string& unit) {
    std::erase(open_, unit);
    advance([&](ChainTree& tree, std::int64_t now) { (void)tree.finish(unit, now); });
}

void Job::fail(const std::string& unit, std::string kind, bool retryable) {
    std::erase(open_, unit);
    advance([&](ChainTree& tree, std::int64_t now) {
        (void)tree.fail(unit,
                        {.kind = std::move(kind), .retryable = retryable, .retry_after_ms = {}},
                        portus::UnitEffect::none, now);
    });
}

void Job::finish(portus::Json data) {
    advance([&](ChainTree& tree, std::int64_t now) {
        end(tree, root(), tree.set_data(std::move(data), now), now);
    });
    std::erase(open_, root());
}

void Job::close(bool broken) noexcept {
    const auto open = std::exchange(open_, {});
    advance([&](ChainTree& tree, std::int64_t now) {
        for (auto unit = open.rbegin(); unit != open.rend(); ++unit) {
            if (stop_.stop_requested()) {
                (void)tree.confirm_cancelled(*unit, portus::UnitEffect::none, now);
            } else if (broken) {
                (void)tree.fail(*unit,
                                {.kind = "internal", .retryable = false, .retry_after_ms = {}},
                                portus::UnitEffect::unknown, now);
            } else {
                // The root of a chain whose unit failed. Its children decide how it ends.
                (void)tree.finish(*unit, now);
            }
        }
    });
}

bool Jobs::has_room(const portus::ChainKey& key, const Slot& slot, std::size_t most) {
    const std::lock_guard lock(mutex_);
    if (entries_.contains(key)) return true;
    const auto same = std::ranges::count_if(
        entries_, [&slot](const auto& entry) { return entry.second.slot == slot; });
    return entries_.size() < most_ && static_cast<std::size_t>(same) < most;
}

void Jobs::run(const portus::ChainKey& key, Slot slot, Body body) {
    std::vector<std::jthread> ended;
    const std::lock_guard lock(mutex_);
    ended.swap(ended_);
    if (closed_) return;
    // The thread cannot leave its entry before this lock is gone.
    entries_.insert_or_assign(
        key,
        Entry{.slot = std::move(slot),
              .thread = std::jthread([this, key, body = std::move(body)](
                                         const std::stop_token& stop) { work(key, body, stop); })});
}

void Jobs::work(const portus::ChainKey& key, const Body& body, const std::stop_token& stop) {
    Job job(key, advance_, stop);
    bool broken = false;
    try {
        body(job);
    } catch (const std::exception&) {
        // The text may name paths on this machine, so the caller only learns that it failed.
        broken = true;
    }
    job.close(broken);
    const std::lock_guard lock(mutex_);
    const auto entry = entries_.find(key);
    if (entry == entries_.end()) return;
    ended_.push_back(std::move(entry->second.thread));
    entries_.erase(entry);
}

void Jobs::stop(const portus::ChainKey& key) {
    const std::lock_guard lock(mutex_);
    const auto entry = entries_.find(key);
    if (entry != entries_.end()) entry->second.thread.request_stop();
}

std::size_t Jobs::active() {
    const std::lock_guard lock(mutex_);
    return entries_.size();
}

void Jobs::close() {
    std::map<portus::ChainKey, Entry> entries;
    std::vector<std::jthread> ended;
    {
        const std::lock_guard lock(mutex_);
        closed_ = true;
        entries.swap(entries_);
        ended.swap(ended_);
    }
    for (auto& [key, entry] : entries) entry.thread.request_stop();
    entries.clear();
}

} // namespace anatomia::service
