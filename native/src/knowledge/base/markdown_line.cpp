#include "knowledge/base/markdown_line.hpp"

#include <lapilli/text.hpp>

#include <algorithm>
#include <array>
#include <cstdint>

namespace anatomia::knowledge {
namespace {
namespace text = lapilli::text;
constexpr std::size_t kMaxTerm = 120;
// The characters `.` does not match.
constexpr std::array<std::string_view, 4> kLineBreaks{"\n", "\r", "\u2028", "\u2029"};

bool has_line_break(std::string_view value) {
    return std::ranges::any_of(kLineBreaks,
                               [value](auto mark) { return value.find(mark) != value.npos; });
}
bool ends_with_line_break(std::string_view value) {
    return std::ranges::any_of(kLineBreaks, [value](auto mark) { return value.ends_with(mark); });
}
bool starts_with_space(std::string_view value) {
    return text::js_trim_start(value).size() != value.size();
}
bool ends_with_space(std::string_view value) {
    return text::js_trim_end(value).size() != value.size();
}
// Every JavaScript space is one UTF-16 unit, so this is slice(1) of a string of spaces.
std::string_view after_first_character(std::string_view value) {
    std::size_t end = std::min<std::size_t>(1, value.size());
    while (end < value.size() && (static_cast<std::uint8_t>(value[end]) & 0xC0U) == 0x80U) ++end;
    return value.substr(end);
}
// Does a character other than a line break remain?
bool has_inline_character(std::string_view value) {
    while (!value.empty()) {
        const auto* mark =
            std::ranges::find_if(kLineBreaks, [value](auto it) { return value.starts_with(it); });
        if (mark == kLineBreaks.end()) return true;
        value.remove_prefix(mark->size());
    }
    return false;
}
} // namespace

std::optional<std::string> text_after_space(std::string_view rest) {
    if (!starts_with_space(rest)) return std::nullopt;
    std::string value{text::js_trim(rest)};
    if (value.empty()) {
        // Spaces alone still match when one is left over for the captured text.
        if (has_inline_character(after_first_character(rest))) return value;
        return std::nullopt;
    }
    if (has_line_break(value)) return std::nullopt;
    return value;
}

std::optional<HeadingLine> heading_line(std::string_view line, std::size_t max_level) {
    const auto level = std::min(line.find_first_not_of('#'), line.size());
    if (level == 0 || level > max_level) return std::nullopt;
    auto value = text_after_space(line.substr(level));
    if (!value) return std::nullopt;
    return HeadingLine{level, std::move(*value)};
}

std::optional<DefinitionLine> definition_line(std::string_view line) {
    const auto colon = line.find(':');
    if (colon == line.npos) return std::nullopt;
    const auto before = line.substr(0, colon);
    if (text::js_length(before) < 2 || !ends_with_space(before)) return std::nullopt;
    std::string term{text::js_trim(before)};
    if (text::js_length(term) > kMaxTerm) return std::nullopt;
    auto rest = line.substr(colon + 1);
    if (rest.starts_with(':')) rest.remove_prefix(1);
    if (!starts_with_space(rest)) return std::nullopt;
    const std::string value{text::js_trim_start(rest)};
    if (value.empty()) {
        if (text::js_length(rest) < 2 || ends_with_line_break(rest)) return std::nullopt;
        return DefinitionLine{std::move(term), {}};
    }
    if (has_line_break(value)) return std::nullopt;
    return DefinitionLine{std::move(term), std::string{text::js_trim_end(value)}};
}

std::optional<KeyValueLine> key_value_line(std::string_view trimmed) {
    const auto colon = trimmed.find(':');
    if (colon == trimmed.npos || colon == 0) return std::nullopt;
    std::string value{text::js_trim_start(trimmed.substr(colon + 1))};
    if (has_line_break(value)) return std::nullopt;
    return KeyValueLine{std::string{text::js_trim(trimmed.substr(0, colon))}, std::move(value)};
}

} // namespace anatomia::knowledge
