#pragma once

#include "common/expected.hpp"
#include "json_order.hpp"

#include <lapilli/json.hpp>
#include <lapilli/process.hpp>

#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace anatomia::cache {

// Thread-safety: thread-safe, non-reentrant. A cached JSON null remains a hit.
// Implementations that accept injected callbacks rely on the same guarantee from callers.
class ICacheStore {
public:
    ICacheStore() = default;
    ICacheStore(const ICacheStore&) = delete;
    ICacheStore& operator=(const ICacheStore&) = delete;
    ICacheStore(ICacheStore&&) = delete;
    ICacheStore& operator=(ICacheStore&&) = delete;
    virtual ~ICacheStore() noexcept = default;
    // Return an empty optional on a miss or an unreadable entry.
    [[nodiscard]] virtual std::optional<lapilli::Json> get(std::string_view key) const = 0;
    // Report local persistence failures. Optional Redis failures degrade silently.
    [[nodiscard]] virtual Expected<bool, std::string> set(std::string_view key,
                                                          const lapilli::Json& value) const = 0;
    // Lossless JS string path. Existing adapters support their normal JSON subset.
    [[nodiscard]] virtual std::optional<CacheValue> get_value(std::string_view key) const;
    // Save JS text without substituting UTF-16 units or changing the cache key.
    [[nodiscard]] virtual Expected<bool, std::string> set_value(std::string_view key,
                                                                const CacheValue& value) const;
};

// Hash the three UTF-8 fields with a NUL between consecutive fields.
[[nodiscard]] std::string versioned_key(std::string_view content_key, std::string_view model_id,
                                        std::string_view template_version);
// Create an independent in-process store.
[[nodiscard]] std::shared_ptr<ICacheStore> create_memory_store();
// Use one atomically replaced JSON file per key, creating the directory lazily.
[[nodiscard]] std::shared_ptr<ICacheStore> create_file_store(std::string_view directory);
// Select Redis before disk and use memory if both settings are blank.
[[nodiscard]] std::shared_ptr<ICacheStore> resolve_cache_store(
    const lapilli::process::EnvList& env = lapilli::process::current_environment());
// Describe the selected backend with the original environment value.
[[nodiscard]] std::string describe_cache_backend(
    const lapilli::process::EnvList& env = lapilli::process::current_environment());

} // namespace anatomia::cache
