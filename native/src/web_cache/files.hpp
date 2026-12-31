#pragma once

#include "web_cache/types.hpp"

#include <string>
#include <string_view>

namespace anatomia::web_cache::files {

// JSON.parse(await readFile(path, "utf8")). A missing file differs from an unreadable one.
struct ReadError {
    bool missing = false;
    std::string message;
};
[[nodiscard]] Expected<Json, ReadError> read_json(std::string_view path);

// The mutations below throw std::runtime_error with the message of the Node fs error.
void make_directory(std::string_view path);
void write_text(std::string_view path, std::string_view bytes);
void rename(std::string_view from, std::string_view to);

// crypto.randomUUID()
[[nodiscard]] std::string random_uuid();

} // namespace anatomia::web_cache::files
