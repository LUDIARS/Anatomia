#include "instrumented.hpp"

#include "obs/vestigium.hpp"

#include <chrono>
#include <utility>

namespace anatomia::cache {
namespace {
class Instrumented final : public ICacheStore {
public:
    Instrumented(std::shared_ptr<ICacheStore> inner, InstrumentOptions options)
        : inner_(std::move(inner)), options_(std::move(options)) {}

    std::optional<lapilli::Json> get(std::string_view key) const override {
        auto value = inner_->get(key);
        observe(key, value.has_value());
        return value;
    }

    std::optional<CacheValue> get_value(std::string_view key) const override {
        auto value = inner_->get_value(key);
        observe(key, value.has_value());
        return value;
    }

    Expected<bool, std::string> set_value(std::string_view key,
                                          const CacheValue& value) const override {
        return inner_->set_value(key, value);
    }

    Expected<bool, std::string> set(std::string_view key,
                                    const lapilli::Json& value) const override {
        return inner_->set(key, value);
    }

private:
    void observe(std::string_view key, bool hit) const {
        ++options_.counters->gets;
        if (hit)
            ++options_.counters->hits;
        else
            ++options_.counters->misses;
        const auto now = std::chrono::duration_cast<std::chrono::milliseconds>(
                             std::chrono::system_clock::now().time_since_epoch())
                             .count();
        const auto* fixed = std::get_if<std::string>(&options_.session);
        const auto session =
            fixed ? *fixed : std::get<std::function<std::string()>>(options_.session)();
        CacheEvent event = {{"kind", "get"},     {"ts", now},  {"session", session},
                            {"ns", options_.ns}, {"hit", hit}, {"key", key}};
        lapilli::Json context = {{"ns", options_.ns}, {"hit", hit}};
        if (options_.model) {
            event["model"] = *options_.model;
            context["model"] = *options_.model;
        }
        if (options_.transcript) options_.transcript->record(event);
        obs::vg_write("debug", hit ? "cache hit" : "cache miss", context);
    }

    std::shared_ptr<ICacheStore> inner_;
    InstrumentOptions options_;
};
} // namespace

std::shared_ptr<CacheCounters> create_counters() { return std::make_shared<CacheCounters>(); }

double hit_rate(const CacheCounters& counters) {
    const auto hits = counters.hits.load();
    const auto gets = counters.gets.load();
    return gets == 0 ? 0 : static_cast<double>(hits) / static_cast<double>(gets);
}

InstrumentedStore instrument_store(std::shared_ptr<ICacheStore> inner, InstrumentOptions options) {
    if (!options.counters) options.counters = create_counters();
    auto counters = options.counters;
    return {.store = std::make_shared<Instrumented>(std::move(inner), std::move(options)),
            .counters = std::move(counters)};
}
} // namespace anatomia::cache
