#pragma once

#include <mutex>

namespace anatomia::obs {
// Thread-safety: thread-safe, non-reentrant. Clang checks access to guarded state
// through both the capability and the scoped guard, including under clang-cl.
class __attribute__((capability("mutex"))) Mutex {
public:
    // Acquire the annotated capability for the current scope.
    void lock() __attribute__((acquire_capability())) { mutex_.lock(); }
    // Release the capability held by this thread.
    void unlock() __attribute__((release_capability())) { mutex_.unlock(); }

private:
    std::mutex mutex_;
};

// The caller keeps the borrowed mutex alive until the guard is destroyed.
class __attribute__((scoped_lockable)) LockGuard {
public:
    // Hold the borrowed mutex until the scope exits.
    explicit LockGuard(Mutex& mutex) __attribute__((acquire_capability(mutex))) : mutex_(mutex) {
        mutex_.lock();
    }
    ~LockGuard() __attribute__((release_capability())) { mutex_.unlock(); }
    LockGuard(const LockGuard&) = delete;
    LockGuard& operator=(const LockGuard&) = delete;

private:
    Mutex& mutex_;
};
} // namespace anatomia::obs
