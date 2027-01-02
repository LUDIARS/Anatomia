#include "web/workers.hpp"

#include <utility>

namespace anatomia::web {

Workers::~Workers() {
    {
        const std::scoped_lock lock(mutex_);
        stopping_ = true;
        pending_.clear();
    }
    wake_.notify_all();
}

void Workers::submit(Task task) {
    const std::scoped_lock lock(mutex_);
    if (stopping_) return;
    pending_.push_back(std::move(task));
    if (pending_.size() > idle_ && threads_.size() < limit_)
        threads_.emplace_back([this] { run(); });
    else
        wake_.notify_one();
}

bool Workers::drain(std::chrono::milliseconds grace) {
    std::unique_lock lock(mutex_);
    stopping_ = true;
    pending_.clear();
    wake_.notify_all();
    // A thread that has left run() counts as idle.
    return settled_.wait_for(lock, grace, [this] { return idle_ == threads_.size(); });
}

void Workers::run() {
    std::unique_lock lock(mutex_);
    while (true) {
        ++idle_;
        settled_.notify_all();
        wake_.wait(lock, [this] { return stopping_ || !pending_.empty(); });
        if (stopping_) return;
        --idle_;
        auto task = std::move(pending_.front());
        pending_.pop_front();
        lock.unlock();
        task();
        // Release what the task holds before it counts as finished.
        task = nullptr;
        lock.lock();
    }
}

} // namespace anatomia::web
