#include "json_order.hpp"
#include "store.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/text.hpp>

#include <filesystem>

namespace anatomia::cache {
namespace {
using lapilli::Json;

class FileStore final : public CacheStore {
public:
    explicit FileStore(std::string_view directory) : directory_(directory) {}

    std::optional<Json> get(std::string_view key) const override {
        const auto raw = lapilli::fs::read_file(path_for(key), lapilli::unlimited);
        if (raw.status != lapilli::fs::ReadStatus::ok || raw.bytes.starts_with("\xEF\xBB\xBF"))
            return std::nullopt;
        return lapilli::json::try_parse(
            lapilli::text::sanitize_utf8(raw.bytes),
            {.max_bytes = lapilli::unlimited, .max_elements = lapilli::unlimited});
    }

    Expected<bool, std::string> set(std::string_view key, const Json& value) const override {
        try {
            lapilli::fs::write_file_atomic(path_for(key),
                                           lapilli::json::stringify(ordered_json(value)));
            return true;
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
};
} // namespace

std::shared_ptr<CacheStore> create_file_store(std::string_view directory) {
    return std::make_shared<FileStore>(directory);
}
} // namespace anatomia::cache
