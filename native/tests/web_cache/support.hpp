#pragma once

#include "common/types.hpp"
#include "web_cache/types.hpp"

#include <lapilli/crypto.hpp>
#include <lapilli/fs.hpp>
#include <lapilli/json.hpp>
#include <lapilli/test/check.hpp>

#include <algorithm>
#include <filesystem>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace anatomia::tests::web_cache {
using lapilli::Json;
namespace web_cache = anatomia::web_cache;

// Read a golden from the working directory of the test.
[[nodiscard]] inline Json golden(const std::string& name) {
    return lapilli::json::parse(lapilli::fs::read_file_or_throw(name, 64U << 20U));
}

// A directory that disappears with the test.
class Scratch {
public:
    Scratch()
        : path_(std::filesystem::canonical(std::filesystem::temp_directory_path()) /
                ("anatomia-web-cache-" + lapilli::crypto::random_hex(8))) {
        std::filesystem::create_directories(path_);
    }
    Scratch(const Scratch&) = delete;
    Scratch& operator=(const Scratch&) = delete;
    Scratch(Scratch&&) = delete;
    Scratch& operator=(Scratch&&) = delete;
    ~Scratch() {
        std::error_code error;
        std::filesystem::remove_all(path_, error);
    }
    [[nodiscard]] std::string file(std::string_view name) const {
        return lapilli::fs::to_utf8(path_ / lapilli::fs::from_utf8(name));
    }

private:
    std::filesystem::path path_;
};

[[nodiscard]] inline std::string replaced(std::string text, std::string_view from,
                                          std::string_view to) {
    for (auto at = text.find(from); at != std::string::npos; at = text.find(from, at + to.size()))
        text.replace(at, from.size(), to);
    return text;
}

[[nodiscard]] inline std::string str(const Json& row, std::string_view key) {
    return row.at(key).get<std::string>();
}
[[nodiscard]] inline std::vector<std::string> strings(const Json& row, std::string_view key) {
    return row.at(key).get<std::vector<std::string>>();
}

[[nodiscard]] inline std::vector<web_cache::SourceRef> sources(const Json& rows) {
    std::vector<web_cache::SourceRef> result;
    for (const auto& row : rows) {
        web_cache::SourceRef ref{str(row, "id"), str(row, "file"), std::nullopt};
        if (!row.at("line").is_null()) ref.line = row.at("line").get<std::size_t>();
        result.push_back(std::move(ref));
    }
    return result;
}

template <class T>
[[nodiscard]] T take(web_cache::CacheResult<T> result) {
    if (!result) throw lapilli::test::Failure(result.error().message);
    return std::move(result).value();
}

} // namespace anatomia::tests::web_cache
