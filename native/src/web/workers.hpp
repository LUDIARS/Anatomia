#pragma once

#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

namespace anatomia::web {

// Threads for the requests that may wait, so that the I/O thread stays free for the other ones.
// A thread is added when all are busy, up to the limit. Later tasks wait for their turn.
// Thread-safety: thread-safe, non-reentrant.
class Workers {
public:
    // Tasks must not throw.
    using Task = std::function<void()>;

    explicit Workers(std::size_t limit) : limit_(limit) {}
    Workers(const Workers&) = delete;
    Workers& operator=(const Workers&) = delete;
    Workers(Workers&&) = delete;
    Workers& operator=(Workers&&) = delete;
    // Drops the tasks that have not started and waits for the others.
    ~Workers();

    void submit(Task task);
    // Drops the tasks that have not started. False when one is still running after the grace.
    [[nodiscard]] bool drain(std::chrono::milliseconds grace);

private:
    void run();

    std::size_t limit_;
    std::mutex mutex_;
    std::condition_variable wake_;
    std::condition_variable settled_;
    std::deque<Task> pending_;
    std::size_t idle_ = 0;
    bool stopping_ = false;
    std::vector<std::jthread> threads_;
};

} // namespace anatomia::web
