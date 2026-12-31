#include "cli/node_files.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/text.hpp>

#include <array>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <system_error>

namespace anatomia::cli {
namespace {
struct NodeCode {
    std::errc error;
    std::string_view text;
};
// The names and descriptions which libuv gives to the failures of a file operation.
constexpr std::array kCodes{
    NodeCode{std::errc::no_such_file_or_directory, "ENOENT: no such file or directory"},
    NodeCode{std::errc::permission_denied, "EACCES: permission denied"},
    NodeCode{std::errc::operation_not_permitted, "EPERM: operation not permitted"},
    NodeCode{std::errc::is_a_directory, "EISDIR: illegal operation on a directory"},
    NodeCode{std::errc::not_a_directory, "ENOTDIR: not a directory"},
    NodeCode{std::errc::file_exists, "EEXIST: file already exists"},
    NodeCode{std::errc::read_only_file_system, "EROFS: read-only file system"},
    NodeCode{std::errc::no_space_on_device, "ENOSPC: no space left on device"},
    NodeCode{std::errc::filename_too_long, "ENAMETOOLONG: name too long"},
    NodeCode{std::errc::too_many_symbolic_link_levels,
             "ELOOP: too many symbolic links encountered"},
};

Unexpected<Error> failed(const std::error_code& code, std::string_view call,
                         std::string_view path = {}) {
    std::string message = "UNKNOWN: unknown error";
    for (const auto& known : kCodes)
        if (code == known.error) message = known.text;
    message.append(", ").append(call);
    if (!path.empty()) message.append(" '").append(path).append("'");
    return Unexpected{Error{std::move(message)}};
}

// Streams report no cause. errno still holds the one from the failed open.
std::error_code last_error() { return {errno, std::generic_category()}; }
} // namespace

Error uncaught(std::string_view message, std::string_view type) {
    return Error{"[anatomia-crash] uncaughtException " + std::string{type} + ": " +
                 std::string{message}};
}

Result crash_on_error(Result result) {
    if (result || result.error().message.starts_with("[anatomia-crash]")) return result;
    return Unexpected{uncaught(result.error().message)};
}

Expected<std::string, Error> read_text(std::string_view path) {
    const auto file = lapilli::fs::from_utf8(path);
    std::error_code ignored;
    errno = 0;
    std::ifstream input(file, std::ios::binary);
    if (!input) return failed(last_error(), "open", path);
    // open() accepts a directory. Only the read fails, without naming the path.
    if (std::filesystem::is_directory(file, ignored))
        return failed(std::make_error_code(std::errc::is_a_directory), "read");
    std::string bytes{std::istreambuf_iterator<char>{input}, {}};
    if (input.bad()) return failed(last_error(), "read");
    return lapilli::text::sanitize_utf8(bytes);
}

Expected<bool, Error> write_text(std::string_view path, std::string_view text) {
    errno = 0;
    std::ofstream output(lapilli::fs::from_utf8(path), std::ios::binary | std::ios::trunc);
    if (!output) return failed(last_error(), "open", path);
    output.write(text.data(), static_cast<std::streamsize>(text.size()));
    output.close();
    if (!output) return failed(last_error(), "write");
    return true;
}

Expected<bool, Error> make_directory(std::string_view path) {
    std::error_code code;
    const auto target = lapilli::fs::from_utf8(path);
    std::filesystem::create_directories(target, code);
    // Node reports the path itself when a file is already there.
    std::error_code ignored;
    if (code && std::filesystem::exists(target, ignored))
        code = std::make_error_code(std::errc::file_exists);
    if (code) return failed(code, "mkdir", path);
    return true;
}

} // namespace anatomia::cli
