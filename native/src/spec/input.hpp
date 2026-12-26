#pragma once
#include "common/js/node_path.hpp"
#include "common/js/regex.hpp"
#include "common/js/text.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/text.hpp>

#include <concepts>
#include <stdexcept>
#include <utility>
namespace anatomia::spec::input {
#ifdef _WIN32
namespace path = node_path::win32;
#else
namespace path = node_path::posix;
#endif
// Load optional source text, allowing path-only matching for unreadable files.
inline std::optional<std::string> read_source(std::string_view file) {
    auto data = lapilli::fs::read_file(lapilli::fs::from_utf8(file), 0x1fffffe8);
    if (data.status != lapilli::fs::ReadStatus::ok) return {};
    return lapilli::text::sanitize_utf8(data.bytes);
}
template <class T>
T checked_regex(Expected<T, js::RegexError> result) {
    if (!result) throw std::runtime_error(result.error().message);
    return std::move(*result);
}
// Apply the JS locale-independent lowercase mapping to UTF-8.
inline std::string lower_case(std::string_view value) {
    auto result = js::to_lower(value);
    if (!result) throw std::runtime_error(std::string(js::to_string(result.error())));
    return std::move(*result);
}
template <class F>
    requires std::invocable<F, std::string>
void each_capture(std::string_view pattern, std::string_view input, F visit) {
    auto expression = checked_regex(js::Regex::compile(pattern, "g"));
    while (const auto found = checked_regex(expression.exec(input))) {
        visit(lapilli::text::to_utf8(found->captures.at(0).value_or(u"")));
    }
}
} // namespace anatomia::spec::input
