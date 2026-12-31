#pragma once
#include "common/js/regex.hpp"
#include "common/js/text.hpp"
#include "map/types.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/json.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <exception>
#include <filesystem>
#include <functional>
#include <new>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

namespace anatomia::map::detail {
// JS default sort compares UTF-16 units. Treat a proper prefix as the
// shorter string without subtracting unsigned lengths in string_view::compare.
struct Utf16Less {
    [[nodiscard]] bool operator()(std::string_view left, std::string_view right) const {
        if (right.starts_with(left)) return left.size() < right.size();
        if (left.starts_with(right)) return false;
        return lapilli::text::js_compare(left, right) < 0;
    }
};
// Keep conversion, I/O and dependency exceptions behind the Expected boundary.
template <class Operation, class... Inputs>
    requires std::invocable<Operation, Inputs...>
[[nodiscard]] auto checked(Operation&& operation, Inputs&&... inputs) noexcept
    -> MapResult<std::invoke_result_t<Operation, Inputs...>> {
    try {
        return std::invoke(std::forward<Operation>(operation), std::forward<Inputs>(inputs)...);
    } catch (const std::bad_alloc&) {
        return Unexpected{MapError{MapErrorCode::ResourceLimit, {}}};
    } catch (const std::exception& error) {
        return Unexpected{MapError{MapErrorCode::Lookup, error.what()}};
    } catch (...) {
        return Unexpected{MapError{MapErrorCode::Lookup, {}}};
    }
}
// ECMAScript WhiteSpace and LineTerminator, as matched by \s and removed by String.trim.
[[nodiscard]] inline bool is_space(char16_t unit) noexcept {
    constexpr std::u16string_view kSpaces =
        u"\t\n\v\f\r \u00a0\u1680\u2000\u2001\u2002\u2003\u2004\u2005\u2006"
        u"\u2007\u2008\u2009\u200a\u2028\u2029\u202f\u205f\u3000\ufeff";
    return kSpaces.find(unit) != kSpaces.npos;
}
// The length of the text up to and including the last occurrence, or 0 without one. rfind() of
// the standard library wraps below zero, which the sanitizer build of this layer refuses.
[[nodiscard]] inline std::size_t end_of_last(std::string_view text, char wanted) noexcept {
    auto end = text.size();
    while (end > 0 && text[end - 1] != wanted) --end;
    return end;
}
// The part after the last slash, like split("/").pop().
[[nodiscard]] inline std::string_view last_segment(std::string_view path) noexcept {
    return path.substr(end_of_last(path, '/'));
}
// Visit lines like split(/\r?\n/) until the callback returns true.
template <class Visit>
void each_line(std::string_view text, const Visit& visit) {
    while (true) {
        const auto end = text.find('\n');
        auto line = text.substr(0, end);
        if (end != text.npos && line.ends_with('\r')) line.remove_suffix(1);
        if (visit(line) || end == text.npos) return;
        text.remove_prefix(end + 1);
    }
}
// Remove a case-insensitive ".md" suffix.
[[nodiscard]] inline std::string_view without_md(std::string_view name) {
    constexpr std::string_view kSuffix = ".md";
    if (name.size() >= kSuffix.size() &&
        lapilli::text::ascii_iequals(name.substr(name.size() - kSuffix.size()), kSuffix))
        name.remove_suffix(kSuffix.size());
    return name;
}
template <class T>
[[nodiscard]] T require(MapResult<T> result) {
    if (!result) throw std::runtime_error(result.error().message);
    return std::move(result).value();
}
template <class T>
[[nodiscard]] T text_value(Expected<T, js::TextError> result) {
    if (!result) throw std::runtime_error(std::string(js::to_string(result.error())));
    return std::move(result).value();
}
[[nodiscard]] inline js::Regex regex(std::string_view pattern, std::string_view flags = "") {
    auto result = js::Regex::compile(pattern, flags);
    if (!result) throw std::runtime_error(result.error().message);
    return std::move(result).value();
}
[[nodiscard]] inline std::optional<js::RegexMatch> exec(js::Regex& pattern, std::string_view text) {
    auto result = pattern.exec(text);
    if (!result) throw std::runtime_error(result.error().message);
    return std::move(result).value();
}
inline constexpr std::size_t kMaxDocumentBytes = 512U << 20U;
// readFile(path, "utf8"), or nothing where it rejects.
[[nodiscard]] inline std::optional<std::string> read_text(const std::filesystem::path& path) {
    auto file = lapilli::fs::read_file(path, kMaxDocumentBytes);
    if (file.status != lapilli::fs::ReadStatus::ok) return std::nullopt;
    return lapilli::text::sanitize_utf8(file.bytes);
}
// JSON.parse on decoded text, which refuses a leading byte order mark.
[[nodiscard]] inline std::optional<lapilli::Json> parse_json(std::string_view bytes) {
    if (bytes.starts_with("\xEF\xBB\xBF")) return std::nullopt;
    return lapilli::json::try_parse(
        lapilli::text::sanitize_utf8(bytes),
        {.max_bytes = kMaxDocumentBytes, .max_elements = lapilli::unlimited});
}
// String.localeCompare as a sort order.
[[nodiscard]] inline int compare(std::string_view left, std::string_view right) {
    return text_value(js::locale_compare(left, right));
}
} // namespace anatomia::map::detail
