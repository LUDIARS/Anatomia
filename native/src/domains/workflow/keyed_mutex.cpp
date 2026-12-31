#include "domains/workflow/keyed_mutex.hpp"

#include "common/js/text.hpp"

#include <lapilli/fs.hpp>

#include <condition_variable>
#include <filesystem>
#include <map>
#include <mutex>
#include <stdexcept>

namespace anatomia::domains::detail {
namespace {
struct Queue {
    std::condition_variable changed;
    std::size_t serving = 0;
    std::size_t next = 0;
};
struct Queues {
    std::mutex mutex;
    std::map<std::string, Queue> repositories;
};
std::string scope_key(std::string_view root) {
    auto path = std::filesystem::absolute(lapilli::fs::from_utf8(root.empty() ? "." : root))
                    .lexically_normal();
    if (path != path.root_path() && path.filename().empty()) path = path.parent_path();
    const auto key = lapilli::fs::to_utf8(path);
#ifdef _WIN32
    const auto folded = js::to_lower(key);
    if (!folded) throw std::runtime_error("invalid workflow path");
    return *folded;
#else
    return key;
#endif
}
// The ticket owns its queue entry until the next writer can enter, even after an exception.
class Ticket {
public:
    Ticket(Queues& all, std::string key) : all_(all), key_(std::move(key)) {
        std::unique_lock lock{all_.mutex};
        auto& queue = all_.repositories[key_];
        const auto turn = queue.next++;
        queue.changed.wait(lock, [&] { return queue.serving == turn; });
    }
    Ticket(const Ticket&) = delete;
    Ticket& operator=(const Ticket&) = delete;
    ~Ticket() noexcept {
        std::lock_guard lock{all_.mutex};
        auto& queue = all_.repositories.at(key_);
        ++queue.serving;
        if (queue.serving == queue.next)
            all_.repositories.erase(key_);
        else
            queue.changed.notify_all();
    }

private:
    Queues& all_;
    std::string key_;
};
} // namespace
WorkflowResult<std::monostate> queue_guard(std::string_view root, const Mutation& task) {
    static Queues queues;
    return attempt([&] {
        const Ticket ticket{queues, scope_key(root)};
        return task();
    });
}
} // namespace anatomia::domains::detail
