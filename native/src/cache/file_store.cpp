#include "json_order.hpp"
#include "store.hpp"

#include <lapilli/fs.hpp>

#include <filesystem>
#include <utility>

#ifdef _WIN32
#include <mutex>
#include <shared_mutex>
#endif

namespace anatomia::cache {
namespace {
using lapilli::Json;
constexpr lapilli::json::JsonLimits kFileLimits{.max_bytes = lapilli::unlimited,
                                                .max_elements = lapilli::unlimited};

// Every write has its own temporary file, so writers of one key never share it.
void place_entry(const std::filesystem::path& path, std::string_view bytes) {
    try {
        lapilli::fs::write_file_atomic(path, bytes);
    } catch (const std::exception&) {
        // Windows can refuse to replace an entry another writer is placing. That entry holds the
        // same value, so only a missing entry is a failure.
        std::error_code unreadable;
        if (!std::filesystem::exists(path, unreadable)) throw;
    }
}

class FileStore final : public ICacheStore {
public:
    explicit FileStore(std::string_view directory) : directory_(directory) {}

    std::optional<Json> get(std::string_view key) const override {
        const auto value = get_value(key);
        if (!value) return std::nullopt;
        auto normal = value->as_json();
        if (!normal) return std::nullopt;
        return std::move(*normal);
    }

    std::optional<CacheValue> get_value(std::string_view key) const override {
        const auto raw = [&] {
#ifdef _WIN32
            const std::shared_lock lock(file_mutex_);
#endif
            return lapilli::fs::read_file(path_for(key), kFileLimits.max_bytes);
        }();
        if (raw.status != lapilli::fs::ReadStatus::ok) return std::nullopt;
        auto value = CacheValue::parse(raw.bytes, kFileLimits);
        if (!value) return std::nullopt;
        return std::move(*value);
    }

    Expected<bool, std::string> set_value(std::string_view key,
                                          const CacheValue& value) const override {
        try {
            const auto path = path_for(key);
            const auto bytes = value.stringify();
#ifdef _WIN32
            const std::unique_lock lock(file_mutex_);
#endif
            place_entry(path, bytes);
            return true;
        } catch (const std::exception& error) {
            return Unexpected(std::string(error.what()));
        }
    }

    Expected<bool, std::string> set(std::string_view key, const Json& value) const override {
        try {
            const auto checked = CacheValue::from_json(value);
            if (!checked) return Unexpected(std::string(to_string(checked.error())));
            return set_value(key, *checked);
        } catch (const std::exception& error) {
            return Unexpected(std::string(error.what()));
        }
    }

private:
    std::filesystem::path path_for(std::string_view key) const {
        return lapilli::fs::from_utf8(directory_ + "/" + std::string(key) + ".json")
            .lexically_normal();
    }
    std::string directory_;
#ifdef _WIN32
    // An open standard file stream can deny replacement of its destination on Windows.
    mutable std::shared_mutex file_mutex_;
#endif
};
} // namespace

std::shared_ptr<ICacheStore> create_file_store(std::string_view directory) {
    return std::make_shared<FileStore>(directory);
}
} // namespace anatomia::cache
