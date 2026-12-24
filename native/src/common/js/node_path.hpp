// Domain: platform-foundation
#pragma once

#include "common/expected.hpp"

#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace anatomia::node_path {

// The five fields returned by path.parse. Trailing separators are ignored.
struct ParsedPath {
    std::string root;
    std::string dir;
    std::string base;
    std::string ext;
    std::string name;
};

// Failures while resolving the base or comparing names in the chosen path dialect.
enum class PathError : std::uint8_t { CurrentDirectory, InvalidEncoding, ResourceLimit };

// Stable diagnostic label with static storage.
[[nodiscard]] std::string_view to_string(PathError error) noexcept;

// Both path dialects are available on every host. Each function borrows UTF-8 paths only
// for the duration of the call. No symlink traversal or filesystem canonicalization.
// resolve and relative may need the current directory when given relative paths.
using Parts = std::span<const std::string_view>;

namespace posix {

inline constexpr char kSep = '/';

// Only a leading slash denotes an absolute POSIX path.
[[nodiscard]] bool is_absolute(std::string_view path) noexcept;
// Resolve dot segments and repeated slashes, preserving a trailing slash.
[[nodiscard]] std::string normalize(std::string_view path);
// Final component with an optional exact suffix removed.
[[nodiscard]] std::string basename(std::string_view path, std::string_view suffix = {});
// Parent portion without normalizing dot segments.
[[nodiscard]] std::string dirname(std::string_view path);
// Last extension including the dot, or empty for names such as ".env".
[[nodiscard]] std::string extname(std::string_view path);
// Split at slashes even when the host uses Windows paths.
[[nodiscard]] ParsedPath parse(std::string_view path);
// Join nonempty parts and normalize once.
[[nodiscard]] std::string join(Parts parts);
// Two-part join, retaining the first part even if the second starts with a slash.
[[nodiscard]] std::string join(std::string_view first, std::string_view second);
// Scan from the right until the path is absolute, then normalize.
[[nodiscard]] Expected<std::string, PathError> resolve(Parts parts) noexcept;
// Resolve path against base, using the current directory if still relative.
[[nodiscard]] Expected<std::string, PathError> resolve(std::string_view base,
                                                       std::string_view path = {}) noexcept;
// Compare resolved paths case-sensitively. Equal paths yield an empty string.
[[nodiscard]] Expected<std::string, PathError> relative(std::string_view from,
                                                        std::string_view to) noexcept;

} // namespace posix

namespace win32 {

inline constexpr char kSep = '\\';

// Accept rooted paths and UNC names. Drive-relative names like C:src stay relative.
[[nodiscard]] bool is_absolute(std::string_view path) noexcept;
// Collapse dot segments with drive and share roots, emitting backslashes.
[[nodiscard]] std::string normalize(std::string_view path);
// Recognize either separator and remove the suffix case-sensitively.
[[nodiscard]] std::string basename(std::string_view path, std::string_view suffix = {});
// Preserve separators in the original parent portion.
[[nodiscard]] std::string dirname(std::string_view path);
// Last extension of the final component, including the dot.
[[nodiscard]] std::string extname(std::string_view path);
// Keep drive letters and UNC shares in the root field.
[[nodiscard]] ParsedPath parse(std::string_view path);
// Join nonempty parts and normalize once, preserving UNC prefixes.
[[nodiscard]] std::string join(Parts parts);
// Two-part join with the same drive and separator rules.
[[nodiscard]] std::string join(std::string_view first, std::string_view second);
// Scan from the right for a device and an absolute path.
[[nodiscard]] Expected<std::string, PathError> resolve(Parts parts) noexcept;
// Resolve path against base, including drive-relative and rooted names.
[[nodiscard]] Expected<std::string, PathError> resolve(std::string_view base,
                                                       std::string_view path = {}) noexcept;
// Compare case-insensitively. Different drives yield the absolute destination.
[[nodiscard]] Expected<std::string, PathError> relative(std::string_view from,
                                                        std::string_view to) noexcept;

} // namespace win32

} // namespace anatomia::node_path
