#pragma once

#include "common/js/node_path.hpp"
#include "common/js/regex.hpp"
#include "common/js/text.hpp"

#include <lapilli/text.hpp>

#include <algorithm>

namespace anatomia::frameworks::scan {
#ifdef _WIN32
namespace path = node_path::win32;
#else
namespace path = node_path::posix;
#endif

// Sort like Node 22's localeCompare. The default JS comparator is used for sort() elsewhere.
[[nodiscard]] inline int compare(std::string_view left, std::string_view right) {
    const auto order = js::locale_compare(left, right);
    return order ? *order : lapilli::text::js_compare(left, right);
}

// Convert a path from the repository without normalizing the input object itself.
[[nodiscard]] inline std::string relative(std::string_view repo, std::string_view file) {
    auto path_result = path::relative(repo, file);
    auto value = path_result ? std::move(*path_result) : std::string(file);
    std::ranges::replace(value, '\\', '/');
    return value;
}

// Capture zero is the entire expression. Others are numbered using JS conventions.
[[nodiscard]] inline std::string group(const js::RegexMatch& match, std::size_t n) {
    if (n == 0) return lapilli::text::to_utf8(match.text);
    if (n > match.captures.size() || !match.captures.at(n - 1)) return {};
    return lapilli::text::to_utf8(*match.captures.at(n - 1));
}

// Share the JS engine's UTF-16 lastIndex between successive matches only within this scan.
[[nodiscard]] inline Expected<std::vector<js::RegexMatch>, js::RegexError> collect(
    js::Regex& regex, std::string_view text, bool unicode = false) {
    const auto saved = regex.last_index();
    std::vector<js::RegexMatch> matches;
    while (true) {
        auto item = regex.exec(text);
        if (!item) {
            regex.set_last_index(saved);
            return Unexpected{item.error()};
        }
        if (!*item) break;
        auto& match = **item;
        if (match.text.empty()) {
            const auto units = lapilli::text::to_utf16(text);
            auto next = match.index + 1;
            if (unicode && next < units.size() && units.at(next - 1) >= 0xd800 &&
                units.at(next - 1) <= 0xdbff && units.at(next) >= 0xdc00 &&
                units.at(next) <= 0xdfff)
                ++next;
            regex.set_last_index(next);
        } else if (regex.last_index() <= match.index) {
            matches.push_back(std::move(match));
            break;
        }
        matches.push_back(std::move(match));
    }
    regex.set_last_index(saved);
    return matches;
}

// Accumulate the first regex failure and return it from the enclosing detector boundary.
struct Matcher {
    std::optional<js::RegexError> error;
    [[nodiscard]] std::vector<js::RegexMatch> all(std::string_view text, std::string_view pattern,
                                                  std::string_view flags = "g") {
        if (error) return {};
        auto regex = js::Regex::compile(pattern, flags);
        if (!regex) {
            error = regex.error();
            return {};
        }
        auto matches = collect(*regex, text, flags.contains('u'));
        if (matches) return std::move(*matches);
        error = matches.error();
        return {};
    }
    [[nodiscard]] std::optional<js::RegexMatch> first(std::string_view text,
                                                      std::string_view pattern,
                                                      std::string_view flags = "") {
        if (error) return std::nullopt;
        auto regex = js::Regex::compile(pattern, flags);
        if (!regex) {
            error = regex.error();
            return std::nullopt;
        }
        auto result = regex->exec(text);
        if (result) return std::move(*result);
        error = result.error();
        return std::nullopt;
    }
    [[nodiscard]] bool test(std::string_view text, std::string_view pattern,
                            std::string_view flags = "") {
        return first(text, pattern, flags).has_value();
    }
};
} // namespace anatomia::frameworks::scan
