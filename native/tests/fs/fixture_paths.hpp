#pragma once

#include <lapilli/json.hpp>

#include <algorithm>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace anatomia::fs::test {
inline constexpr bool kWindowsFixturePaths = std::filesystem::path::preferred_separator == '\\';

// Only a fixture root itself or a path below it becomes a recorded placeholder.
inline std::optional<std::string> fixture_path(std::string_view path, std::string_view root,
                                               std::string_view placeholder,
                                               bool windows = kWindowsFixturePaths) {
    if (root.empty()) return std::nullopt;
    std::string value(path), prefix(root);
    if (windows) {
        std::ranges::replace(value, '\\', '/');
        std::ranges::replace(prefix, '\\', '/');
    }
    if (value == prefix) return std::string(placeholder);
    if (!value.starts_with(prefix) || value[prefix.size()] != '/') return std::nullopt;
    return std::string(placeholder) + value.substr(prefix.size());
}

// Visit values only. The surrounding comparison still checks JSON order, types and bytes.
inline void mask_fixture_paths(lapilli::Json& value, std::string_view root,
                               std::string_view placeholder) {
    if (auto* text = value.get_ptr<std::string*>()) {
        if (auto path = fixture_path(*text, root, placeholder)) *text = std::move(*path);
    } else if (value.is_object() || value.is_array()) {
        for (auto& child : value) mask_fixture_paths(child, root, placeholder);
    }
}
} // namespace anatomia::fs::test
