#include "web_cache/files.hpp"

#include "common/js/object.hpp"

#include <lapilli/crypto.hpp>
#include <lapilli/fs.hpp>

#include <cerrno>
#include <filesystem>
#include <stdexcept>
#include <system_error>

namespace anatomia::web_cache::files {
namespace {
// The longest string that V8 can hold, and so the largest file that Node could read here.
constexpr std::size_t kMaxBytes = 0x1fffffe8;

// The libuv name and text for the codes that a cache directory can produce.
std::string reason(const std::error_code& error) {
    const auto is = [&](std::errc code) { return error == code; };
    if (is(std::errc::no_such_file_or_directory)) return "ENOENT: no such file or directory";
    if (is(std::errc::not_a_directory)) return "ENOTDIR: not a directory";
    if (is(std::errc::is_a_directory)) return "EISDIR: illegal operation on a directory";
    if (is(std::errc::permission_denied)) return "EACCES: permission denied";
    if (is(std::errc::operation_not_permitted)) return "EPERM: operation not permitted";
    if (is(std::errc::file_exists)) return "EEXIST: file already exists";
    if (is(std::errc::directory_not_empty)) return "ENOTEMPTY: directory not empty";
    if (is(std::errc::no_space_on_device)) return "ENOSPC: no space left on device";
    if (is(std::errc::read_only_file_system)) return "EROFS: read-only file system";
    if (is(std::errc::filename_too_long)) return "ENAMETOOLONG: name too long";
    return "EIO: i/o error";
}
} // namespace

Expected<Json, ReadError> read_json(std::string_view path) {
    const auto file = lapilli::fs::read_file(lapilli::fs::from_utf8(path), kMaxBytes);
    if (file.status != lapilli::fs::ReadStatus::ok)
        return Unexpected{
            ReadError{file.status == lapilli::fs::ReadStatus::missing, std::string{file.error}}};
    // JSON.parse refuses a byte order mark, and the parser below skips it.
    if (file.bytes.starts_with("\xEF\xBB\xBF"))
        return Unexpected{ReadError{false, "Unexpected token in JSON at position 0"}};
    try {
        auto value =
            lapilli::json::parse(file.bytes, {.max_bytes = kMaxBytes, .max_elements = kMaxBytes});
        js::order_keys(value);
        return value;
    } catch (const lapilli::json::JsonError& error) {
        return Unexpected{ReadError{false, error.what()}};
    }
}

void make_directory(std::string_view path) {
    std::error_code error;
    std::filesystem::create_directories(lapilli::fs::from_utf8(path), error);
    if (error) throw std::runtime_error(reason(error) + ", mkdir '" + std::string{path} + "'");
}

void write_text(std::string_view path, std::string_view bytes) {
    errno = 0;
    try {
        lapilli::fs::write_file(lapilli::fs::from_utf8(path), bytes, false);
    } catch (const lapilli::fs::FsError&) {
        const std::error_code error{errno, std::generic_category()};
        throw std::runtime_error(reason(error) + ", open '" + std::string{path} + "'");
    }
}

void rename(std::string_view from, std::string_view to) {
    std::error_code error;
    std::filesystem::rename(lapilli::fs::from_utf8(from), lapilli::fs::from_utf8(to), error);
    if (error)
        throw std::runtime_error(reason(error) + ", rename '" + std::string{from} + "' -> '" +
                                 std::string{to} + "'");
}

std::string random_uuid() {
    auto hex = lapilli::crypto::random_hex(16);
    hex.at(12) = '4';
    // The variant bits are 10, so this digit is one of 8, 9, a and b.
    const auto digit = std::string_view{"0123456789abcdef"}.find(hex.at(16));
    hex.at(16) = std::string_view{"89ab"}.at(digit % 4);
    for (const std::size_t at : {8U, 13U, 18U, 23U}) hex.insert(at, 1, '-');
    return hex;
}

} // namespace anatomia::web_cache::files
