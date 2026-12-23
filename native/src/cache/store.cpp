#include "store.hpp"

#include "obs/mutex.hpp"

#include <lapilli/crypto.hpp>
#include <lapilli/ordered.hpp>

namespace anatomia::cache {
namespace {
using lapilli::Json;

class MemoryStore final : public CacheStore {
public:
    std::optional<Json> get(std::string_view key) const override {
        const obs::LockGuard lock(mutex_);
        return values_.get_copy(std::string(key));
    }

    Expected<bool, std::string> set(std::string_view key, const Json& value) const override {
        const obs::LockGuard lock(mutex_);
        values_.set(std::string(key), value);
        return true;
    }

private:
    mutable obs::Mutex mutex_;
    mutable lapilli::OrderedMap<std::string, Json> values_ __attribute__((guarded_by(mutex_)));
};

} // namespace

std::string versioned_key(std::string_view content_key, std::string_view model_id,
                          std::string_view template_version) {
    std::string input(content_key);
    input.push_back('\0');
    input.append(model_id);
    input.push_back('\0');
    input.append(template_version);
    return lapilli::crypto::sha256_hex(input);
}

std::shared_ptr<CacheStore> create_memory_store() { return std::make_shared<MemoryStore>(); }
} // namespace anatomia::cache
