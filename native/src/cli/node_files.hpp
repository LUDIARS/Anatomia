#pragma once

#include "cli/registry.hpp"

#include <string>
#include <string_view>

namespace anatomia::cli {

// An exception that main() leaves to the crash logger, which prints the class name and message.
[[nodiscard]] Error uncaught(std::string_view message, std::string_view type = "Error");
// Apply uncaught() to the failure of a command body. Completed output passes through.
[[nodiscard]] Result crash_on_error(Result result);

// readFile(path, "utf8"): malformed bytes become U+FFFD.
[[nodiscard]] Expected<std::string, Error> read_text(std::string_view path);
// writeFile(path, text, "utf8"): a missing directory is an error.
[[nodiscard]] Expected<bool, Error> write_text(std::string_view path, std::string_view text);
// mkdir(path, { recursive: true })
[[nodiscard]] Expected<bool, Error> make_directory(std::string_view path);

} // namespace anatomia::cli
