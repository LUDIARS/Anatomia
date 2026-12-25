#pragma once
#include "common/js/node_path.hpp"
#include "common/js/text.hpp"

#include <lapilli/text.hpp>

#include <algorithm>
#include <stdexcept>
namespace anatomia::domains::paths {
#ifdef _WIN32
namespace host = node_path::win32;
#else
namespace host = node_path::posix;
#endif
// Convert Windows separators before evaluating repository path patterns.
inline std::string forward_slashes(std::string value) {
    std::ranges::replace(value, '\\', '/');
    return value;
}
// Recognize a drive or UNC root regardless of the current host.
inline bool is_windows_path(std::string_view path) {
    constexpr std::string_view kLetters = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
    return path.starts_with("//") || (path.size() >= 2 && kLetters.contains(path.front()) &&
                                      path[1] == ':' && (path.size() == 2 || path[2] == '/'));
}
// Collapse dot segments with the path dialect implied by the input.
inline std::string normalize_path(std::string path) {
    std::ranges::replace(path, '\\', '/');
    if (path.starts_with("./")) path.erase(0, 2);
    if (path.empty()) return path;
    path = forward_slashes(is_windows_path(path) ? node_path::win32::normalize(path)
                                                 : node_path::posix::normalize(path));
    if (path == ".") return {};
    if (path == "/") return path;
    if (path.starts_with("./")) path.erase(0, 2);
    while (path.ends_with('/')) path.pop_back();
    return path;
}
// Apply the JS locale-independent lowercase mapping to UTF-8.
inline std::string lower_case(std::string_view value) {
    auto result = js::to_lower(value);
    if (!result) throw std::runtime_error(std::string(js::to_string(result.error())));
    return std::move(*result);
}
// Compare Windows roots case-insensitively while preserving the original suffix.
inline std::string relative_path(std::string_view file, std::string_view root) {
    auto path = normalize_path(std::string(file));
    const auto base = normalize_path(std::string(root));
    if (base.empty()) return path;
    const auto prefix = base == "/" ? base : base + "/";
    const auto inside = is_windows_path(base) ? lower_case(path).starts_with(lower_case(prefix))
                                              : path.starts_with(prefix);
    return inside ? lapilli::text::js_slice(
                        path, static_cast<long long>(lapilli::text::js_length(prefix)))
                  : path;
}
} // namespace anatomia::domains::paths
