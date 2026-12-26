// @spec C++ code-level static checks
#pragma once
#include "common/js/regex.hpp"
#include "common/js/text.hpp"

#include <lapilli/text.hpp>

#include <stdexcept>
#include <utility>

namespace anatomia::code_checks::matching {
// A failed regex operation cannot be treated as a rule miss.
template <class T>
T require_match_result(Expected<T, js::RegexError> result) {
    if (!result) throw std::runtime_error(result.error().message);
    return std::move(*result);
}
// Compile fixed expressions once per rule invocation.
inline js::Regex compile_pattern(std::string_view pattern, std::string_view flags = "") {
    return require_match_result(js::Regex::compile(pattern, flags));
}
// Keep the same en-US ordering for file collection and finding sort.
inline int compare_names(std::string_view left, std::string_view right) {
    const auto result = js::locale_compare(left, right);
    if (!result) throw std::runtime_error(std::string(js::to_string(result.error())));
    return *result;
}
// Split CRLF and LF, preserving lone carriage returns and a trailing empty line.
inline std::vector<std::string_view> split_lines(std::string_view text) {
    std::vector<std::string_view> lines;
    while (true) {
        const auto end = text.find('\n');
        if (end == std::string_view::npos) break;
        auto line = text.substr(0, end);
        if (line.ends_with('\r')) line.remove_suffix(1);
        lines.push_back(line);
        text.remove_prefix(end + 1);
    }
    lines.push_back(text);
    return lines;
}
} // namespace anatomia::code_checks::matching
