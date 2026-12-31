#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace anatomia::knowledge {

// Linear-time readers for one UTF-8 Markdown line. Whitespace, lengths and line breaks follow
// JavaScript, so a line may still hold CR, U+2028 or U+2029.

struct HeadingLine {
    std::size_t level = 0;
    std::string text;
};
struct DefinitionLine {
    std::string term;
    std::string text;
};
struct KeyValueLine {
    std::string key;
    std::string value;
};

// The trimmed text after at least one space. The text is empty when only spaces follow the first.
[[nodiscard]] std::optional<std::string> text_after_space(std::string_view rest);
// An ATX heading of at most max_level marks.
[[nodiscard]] std::optional<HeadingLine> heading_line(std::string_view line, std::size_t max_level);
// `term : text` or `term :: text`. The term holds at most 120 UTF-16 units and no colon.
[[nodiscard]] std::optional<DefinitionLine> definition_line(std::string_view line);
// `key: value` of a trimmed frontmatter line. The value may be empty.
[[nodiscard]] std::optional<KeyValueLine> key_value_line(std::string_view trimmed);

} // namespace anatomia::knowledge
