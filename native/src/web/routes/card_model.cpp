// @spec プロジェクト管理 API
#include "web/routes/card_model.hpp"

#include "cache/instrumented.hpp"
#include "cache/session_context.hpp"
#include "project/model.hpp"

#include <optional>
#include <stdexcept>
#include <utility>

namespace anatomia::web::detail {
namespace {
void distill(const CardModel& model, const core::AnalysisContext& context,
             const std::stop_token& stop) {
    if (!context.domains) return;
    for (const auto& domain : *context.domains) {
        if (stop.stop_requested()) return;
        if (domain.implementors.empty()) continue;
        // The next domain is still worth a card.
        static_cast<void>(domains::generate_card(domain.domain, domain, context.graph, model.llm,
                                                 model.cards.get(), {.model_id = model.id}));
    }
}
} // namespace

CardModel::CardModel() : cards(cache::resolve_cache_store()) {
    auto providers = project::detail::measured_providers();
    if (!providers) throw std::runtime_error(providers.error().message);
    llm = project::detail::completion(std::move(providers->llm));
    id = providers->llm_model_id;
    const auto& observer = project::detail::measurement();
    if (!observer.enabled) return;
    const auto session = [fallback = observer.session] {
        return cache::current_session().value_or(fallback);
    };
    cards = cache::instrument_store(std::move(cards), {.ns = "card",
                                                       .transcript = observer.transcript,
                                                       .session = session,
                                                       .model = id,
                                                       .counters = nullptr})
                .store;
}

CardWarmer::~CardWarmer() {
    worker_.request_stop();
    if (worker_.joinable()) worker_.join();
}

void CardWarmer::enqueue(ContextSource::Context context) {
    const std::scoped_lock lock(mutex_);
    pending_.push_back(std::move(context));
    if (!worker_.joinable())
        worker_ = std::jthread([this](const std::stop_token& stop) { drain(stop); });
    wake_.notify_one();
}

void CardWarmer::drain(const std::stop_token& stop) {
    std::optional<CardModel> model;
    while (true) {
        ContextSource::Context context;
        {
            std::unique_lock lock(mutex_);
            if (!wake_.wait(lock, stop, [this] { return !pending_.empty(); })) return;
            context = std::move(pending_.front());
            pending_.pop_front();
        }
        try {
            if (!model) model.emplace();
            distill(*model, *context, stop);
        } catch (const std::exception&) {
            // Warming the cache is optional.
        }
    }
}
} // namespace anatomia::web::detail
