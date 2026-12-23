#pragma once

#include "common/expected.hpp"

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
};
using CacheStore = ICacheStore;

// Hash the three UTF-8 fields with a NUL between consecutive fields.
[[nodiscard]] std::string versioned_key(std::string_view content_key, std::string_view model_id,
                                        std::string_view template_version);
// Create an independent in-process store.
[[nodiscard]] std::shared_ptr<CacheStore> create_memory_store();
// Use one atomically replaced JSON file per key, creating the directory lazily.
[[nodiscard]] std::shared_ptr<CacheStore> create_file_store(std::string_view directory);
// Select Redis before disk and use memory if both settings are blank.
[[nodiscard]] std::shared_ptr<CacheStore> resolve_cache_store(
    const lapilli::process::EnvList& env = lapilli::process::current_environment());
// Describe the selected backend with the original environment value.
[[nodiscard]] std::string describe_cache_backend(
    const lapilli::process::EnvList& env = lapilli::process::current_environment());

} // namespace anatomia::cache
