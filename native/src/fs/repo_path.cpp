#include "fs/repo_path.hpp"

#include <lapilli/text.hpp>

#include <unicode/locid.h>
#include <unicode/unistr.h>

#include <algorithm>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace anatomia::fs {
namespace {

std::string slash_path(std::string_view path) {
    std::string text{path};
    std::ranges::replace(text, '\\', '/');
    if (text.starts_with("./")) text.erase(0, 2);
    return text;
}

bool has_drive(std::string_view path) {
    if (path.size() < 2 || path[1] != ':' || (path.size() > 2 && path[2] != '/')) return false;
    const char letter = path.front();
    return (letter >= 'A' && letter <= 'Z') || (letter >= 'a' && letter <= 'z');
}

struct PathRoot {
    std::string prefix;
    std::size_t offset = 0;
};

// UNC locks both server and share against "..". The Windows device namespaces
// //?/ and //./ lock only the device prefix, so their next component may be removed.
PathRoot path_root(std::string_view path) {
    if (has_drive(path)) return {std::string{path.substr(0, 2)}, 2};
    if (!path.starts_with('/')) return {};
    if (!path.starts_with("//") || path.starts_with("///")) return {"/", 1};
    const auto server_end = path.find('/', 2);
    if (server_end == path.npos) return {"/", 1};
    const auto share = path.find_first_not_of('/', server_end);
    if (share == path.npos) return {"/", 1};
    const auto server = path.substr(0, server_end);
    if (server == "//." || server == "//?") return {std::string{server}, share};
    const auto end = path.find('/', share);
    return {std::string{server} + "/" + std::string{path.substr(share, end - share)}, end};
}

// Resolve dot segments without removing a drive, server or share root.
std::string normalize_segments(std::string_view path) {
    const auto text = slash_path(path);
    auto [result, offset] = path_root(text);
    if (text.size() == 2 && has_drive(text)) return text + ".";
    const bool absolute = !result.empty();

    std::vector<std::string> segments;
    while (offset < text.size()) {
        const auto end = text.find('/', offset);
        auto segment = text.substr(offset, end - offset);
        offset = end == text.npos ? text.size() : end + 1;
        if (segment.empty() || segment == ".") continue;
        if (segment == "..") {
            if (!segments.empty() && segments.back() != "..") {
                segments.pop_back();
                continue;
            }
            if (absolute) continue;
        }
        segments.push_back(std::move(segment));
    }
    for (const auto& segment : segments) {
        if (!result.empty() && result != "/") result += '/';
        result += segment;
    }
    return result;
}

icu::UnicodeString lower(std::string_view text) {
    auto result = icu::UnicodeString::fromUTF8(text);
    result.toLower(icu::Locale::getRoot());
    return result;
}

} // namespace

std::string normalize_slashes(std::string_view path) {
    if (path == "/" || path == "\\") return "/";
    auto result = slash_path(path);
    while (result.ends_with('/')) result.pop_back();
    return result;
}

std::string to_repo_relative(std::string_view path, std::string_view repo_root) {
    const auto normalized = normalize_segments(path);
    const auto root = normalize_segments(repo_root);
    if (root.empty()) return normalized;
    const auto prefix = root == "/" ? root : root + "/";
    if (has_drive(root) || root.starts_with("//")) {
        if (!lower(normalized).startsWith(lower(prefix))) return normalized;
        // JS slices the original string by the original prefix's UTF-16 length.
        return lapilli::text::js_slice(normalized,
                                       static_cast<long long>(lapilli::text::js_length(prefix)));
    }
    return normalized.starts_with(prefix) ? normalized.substr(prefix.size()) : normalized;
}

Expected<std::string, std::string> from_repo_relative(std::string_view rel_path,
                                                      std::string_view repo_root) {
    auto normalized = normalize_segments(rel_path);
    const auto root = normalize_segments(repo_root);
    if (root.empty() || normalized.empty()) return normalized;
    if (has_drive(normalized) || normalized.starts_with('/')) {
        return Unexpected(std::string{"expected a repo-relative path"});
    }
    if (normalized == ".." || normalized.starts_with("../")) {
        return Unexpected(std::string{"repo-relative path escapes its root"});
    }
    return root == "/" ? "/" + normalized : root + "/" + normalized;
}

} // namespace anatomia::fs
