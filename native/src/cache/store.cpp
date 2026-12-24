#include "store.hpp"

#include "obs/mutex.hpp"

#include <lapilli/crypto.hpp>
#include <lapilli/ordered.hpp>

#include <utility>

namespace anatomia::cache {
namespace {
using lapilli::Json;

class MemoryStore final : public ICacheStore {
public:
    std::optional<Json> get(std::string_view key) const override {
        const auto value = get_value(key);
        if (!value) return std::nullopt;
        auto normal = value->as_json();
        if (!normal) return std::nullopt;
        return std::move(*normal);
    }

    Expected<bool, std::string> set(std::string_view key, const Json& value) const override {
        const auto checked = CacheValue::from_json(value);
        if (!checked) return Unexpected(std::string(to_string(checked.error())));
        return set_value(key, *checked);
    }

    std::optional<CacheValue> get_value(std::string_view key) const override {
        const obs::LockGuard lock(mutex_);
        const auto* entry = values_.get(std::string(key));
        if (!entry) return std::nullopt;
        return *entry;
    }

    Expected<bool, std::string> set_value(std::string_view key,
                                          const CacheValue& value) const override {
        const obs::LockGuard lock(mutex_);
        values_.set(std::string(key), value);
        return true;
    }

private:
    mutable obs::Mutex mutex_;
    mutable lapilli::OrderedMap<std::string, CacheValue> values_
        __attribute__((guarded_by(mutex_)));
};

} // namespace

std::optional<CacheValue> ICacheStore::get_value(std::string_view key) const {
    const auto result = get(key);
    if (!result) return std::nullopt;
    auto checked = CacheValue::from_json(*result);
    if (!checked) return std::nullopt;
    return std::move(*checked);
}

Expected<bool, std::string> ICacheStore::set_value(std::string_view key,
                                                   const CacheValue& value) const {
    const auto normal = value.as_json();
    if (!normal) return Unexpected(std::string("This cache adapter requires UTF-8 JSON"));
    return set(key, *normal);
}

std::string versioned_key(std::string_view content_key, std::string_view model_id,
                          std::string_view template_version) {
    std::string input(content_key);
    input.push_back('\0');
    input.append(model_id);
    input.push_back('\0');
    input.append(template_version);
    return lapilli::crypto::sha256_hex(input);
}

std::shared_ptr<ICacheStore> create_memory_store() { return std::make_shared<MemoryStore>(); }
} // namespace anatomia::cache
