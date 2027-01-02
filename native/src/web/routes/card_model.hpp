#pragma once

#include "domains/core/card.hpp"
#include "web/routes/app.hpp"

#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

namespace anatomia::web::detail {

// The model and the card cache of one server, resolved from the environment on first use. With
// ANATOMIA_CACHE_LOG the cache records its hits and misses.
struct CardModel {
    CardModel();

    domains::LLMClient llm;
    std::string id;
    std::shared_ptr<domains::CardCache> cards;
};

// Distill the cards of analyzed projects on a thread of its own, so that later verify and context
// calls hit the cache. Failures are ignored. It holds no project lock: a context is immutable.
class CardWarmer {
public:
    CardWarmer() = default;
    CardWarmer(const CardWarmer&) = delete;
    CardWarmer& operator=(const CardWarmer&) = delete;
    CardWarmer(CardWarmer&&) = delete;
    CardWarmer& operator=(CardWarmer&&) = delete;
    // Waits for the model call in progress and drops the remaining ones.
    ~CardWarmer();

    void enqueue(ContextSource::Context context);

private:
    void drain(const std::stop_token& stop);

    std::mutex mutex_;
    std::condition_variable_any wake_;
    std::deque<ContextSource::Context> pending_;
    std::jthread worker_;
};

} // namespace anatomia::web::detail
