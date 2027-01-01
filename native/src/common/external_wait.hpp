#pragma once

#include <mutex>
#include <utility>

namespace anatomia {

// The lock under which a thread serves requests, given up while it waits for another process or
// host. A Node server serves other requests during such an await, and so does this one.
class ServingLock {
public:
    explicit ServingLock(std::mutex& mutex)
        : lock_(mutex), previous_(std::exchange(current(), this)) {}
    ServingLock(const ServingLock&) = delete;
    ServingLock& operator=(const ServingLock&) = delete;
    ServingLock(ServingLock&&) = delete;
    ServingLock& operator=(ServingLock&&) = delete;
    ~ServingLock() noexcept { current() = previous_; }

private:
    friend class ExternalWait;
    static ServingLock*& current() noexcept {
        thread_local ServingLock* value = nullptr;
        return value;
    }

    std::unique_lock<std::mutex> lock_;
    ServingLock* previous_;
};

// Put one around a call that waits for a model, a child process or a host, and nothing else.
// Without a serving lock it does nothing. Hold no other mutex here: a request that is served in
// the meantime may need it. State behind the serving lock can change before this scope ends.
class ExternalWait {
public:
    ExternalWait() : released_(std::exchange(ServingLock::current(), nullptr)) {
        if (released_ != nullptr) released_->lock_.unlock();
    }
    ExternalWait(const ExternalWait&) = delete;
    ExternalWait& operator=(const ExternalWait&) = delete;
    ExternalWait(ExternalWait&&) = delete;
    ExternalWait& operator=(ExternalWait&&) = delete;
    ~ExternalWait() noexcept {
        if (released_ == nullptr) return;
        released_->lock_.lock();
        ServingLock::current() = released_;
    }

private:
    ServingLock* released_;
};

} // namespace anatomia
