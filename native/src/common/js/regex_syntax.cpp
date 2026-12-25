#include "common/js/regex_syntax.hpp"

#include <lapilli/text.hpp>

#include <libregexp.h>

#include <algorithm>
#include <array>
#include <utility>

namespace anatomia::js::syntax {
namespace {
using View = std::string_view;

struct Flag {
    char letter;
    int mask;
};
constexpr std::array kFlags{
    Flag{'d', LRE_FLAG_INDICES},      Flag{'g', LRE_FLAG_GLOBAL}, Flag{'i', LRE_FLAG_IGNORECASE},
    Flag{'m', LRE_FLAG_MULTILINE},    Flag{'s', LRE_FLAG_DOTALL}, Flag{'u', LRE_FLAG_UNICODE},
    Flag{'v', LRE_FLAG_UNICODE_SETS}, Flag{'y', LRE_FLAG_STICKY},
};

int mask_for(char flag) noexcept {
    for (const auto [letter, mask] : kFlags)
        if (letter == flag) return mask;
    return 0;
}

bool unicode(int flags) noexcept {
    return (flags & (LRE_FLAG_UNICODE | LRE_FLAG_UNICODE_SETS)) != 0;
}

// Compare the decimal strings without overflowing on very long counts.
bool reversed(View bounds) {
    const auto comma = bounds.find(',');
    if (comma == View::npos || comma == 0 || comma + 1 == bounds.size()) return false;
    if (bounds.find_first_not_of("0123456789,") != View::npos) return false;
    auto lower = bounds.substr(0, comma);
    auto upper = bounds.substr(comma + 1);
    while (lower.starts_with('0')) lower.remove_prefix(1);
    while (upper.starts_with('0')) upper.remove_prefix(1);
    return lower.size() == upper.size() ? lower > upper : lower.size() > upper.size();
}

bool has_reversed_bounds(View pattern) {
    for (auto brace = pattern.find('{'); brace != View::npos;
         brace = pattern.find('{', brace + 1)) {
        const auto bounds = pattern.substr(brace + 1);
        const auto close = bounds.find('}');
        if (close == View::npos) break;
        if (reversed(bounds.substr(0, close))) return true;
    }
    return false;
}

// Distinguish misplaced quantifiers from illegal bounds and lookaround assertions.
View quantifier_error(View pattern, int flags, View reason) {
    if (reason == "nothing to repeat") {
        const bool lookahead = pattern.contains("(?=") || pattern.contains("(?!");
        if ((lookahead && unicode(flags)) || pattern.contains("(?<=") || pattern.contains("(?<!"))
            return "Invalid quantifier";
        return "Nothing to repeat";
    }
    if (reason == "invalid repetition count")
        return has_reversed_bounds(pattern) ? "numbers out of order in {} quantifier"
                                            : "Incomplete quantifier";
    const auto brace = pattern.find('{');
    if (brace != View::npos && brace + 1 < pattern.size() && pattern[brace + 1] >= '0' &&
        pattern[brace + 1] <= '9' && pattern.contains('}'))
        return "Nothing to repeat";
    return "Lone quantifier brackets";
}

View property_error(View pattern) {
    const auto at = std::min(pattern.find("\\p"), pattern.find("\\P"));
    auto begin = std::min(at, pattern.size());
    while (begin > 0 && pattern[begin - 1] != '[' && pattern[begin - 1] != ']') --begin;
    if (begin > 0 && pattern[begin - 1] == '[') return "Invalid property name in character class";
    return "Invalid property name";
}

// Restrict the escaped class check to bracket expressions that contain a range.
View range_error(View pattern) {
    for (auto open = pattern.find('['); open != View::npos; open = pattern.find('[', open + 1)) {
        const auto tail = pattern.substr(open + 1);
        const auto body = tail.substr(0, tail.find(']'));
        if (!body.contains('-')) continue;
        for (const auto escape : {"\\d", "\\D", "\\w", "\\W", "\\s", "\\S", "\\p", "\\P"})
            if (body.contains(escape)) return "Invalid character class";
    }
    return "Range out of order in character class";
}

View escape_error(View pattern) {
    // A completed Unicode escape before an invalid identity escape must not
    // change the latter's diagnostic.
    auto pos = pattern.size();
    while (pos > 0 && pattern[pos - 1] != '\\') --pos;
    if (pos > 0 && pos < pattern.size() && View{"uc"}.contains(pattern[pos]))
        return "Invalid Unicode escape";
    return "Invalid escape";
}

View end_error(View pattern) {
    auto begin = pattern.size();
    while (begin > 0 && pattern[begin - 1] == '\\') --begin;
    return (pattern.size() - begin) % 2 ? "\\ at end of pattern" : "Unterminated character class";
}

// Stable messages in the pinned libregexp version, with no pattern-dependent fields.
struct Diagnostic {
    View reason;
    View message;
};
constexpr std::array kMessages{
    Diagnostic{"expecting ')'", "Unterminated group"},
    Diagnostic{"extraneous characters at the end", "Unmatched ')'"},
    Diagnostic{"invalid group name", "Invalid capture group name"},
    Diagnostic{"duplicate group name", "Duplicate capture group name"},
    Diagnostic{"expecting group name", "Invalid named reference"},
    Diagnostic{"group name not defined", "Invalid named capture referenced"},
    Diagnostic{"invalid character in class", "Invalid character in character class"},
    Diagnostic{"invalid class set", "Invalid set operation in character class"},
    Diagnostic{"invalid operation", "Invalid set operation in character class"},
    Diagnostic{"negated character class", "Negated character class may contain strings"},
    Diagnostic{"too many", "Regular expression too large"},
    Diagnostic{"invalid decimal", "Invalid escape"},
    Diagnostic{"back reference", "Invalid escape"},
};

// V8 reports different reasons for several errors sharing a libregexp diagnostic.
View description(View pattern, int flags, View reason) {
    for (const auto& entry : kMessages)
        if (reason.starts_with(entry.reason)) return entry.message;
    if (reason == "unexpected end") return end_error(pattern);
    if (reason == "invalid class range") return range_error(pattern);
    if (reason == "nothing to repeat" || reason == "invalid repetition count" ||
        reason == "syntax error")
        return quantifier_error(pattern, flags, reason);
    if (reason == "expecting '}'") {
        if (pattern.contains("\\p{") || pattern.contains("\\P{")) return property_error(pattern);
        return "Incomplete quantifier";
    }
    if (reason.starts_with("unknown unicode") || reason == "expecting '{' after \\p")
        return property_error(pattern);
    if (reason.starts_with("invalid escape") || reason == "malformed unicode char")
        return escape_error(pattern);
    return "Invalid group";
}
} // namespace

Expected<int, RegexError> parse_flags(View flags) {
    int result = 0;
    for (const auto flag : flags) {
        const int mask = mask_for(flag);
        if (mask == 0 || (mask & result) != 0 || (unicode(mask) && unicode(result)))
            return Unexpected{RegexError{
                RegexErrorCode::InvalidFlags,
                "Invalid flags supplied to RegExp constructor '" + std::string{flags} + "'"}};
        result |= mask;
    }
    return result;
}

RegexError invalid(View pattern, int flags, View reason) {
    std::string message{"Invalid regular expression: /"};
    message += pattern;
    message += '/';
    for (const auto [letter, mask] : kFlags)
        if ((flags & mask) != 0) message += letter;
    message += ": ";
    message += description(pattern, flags, reason);
    return {RegexErrorCode::InvalidPattern, std::move(message)};
}

bool has_modifiers(View pattern, int flags) noexcept {
    // Inline i/m/s modifiers are supported by QuickJS, but not by Node 22.
    std::size_t depth = 0;
    for (std::size_t i = 0; i < pattern.size(); ++i) {
        const char unit = pattern[i];
        if (unit == '\\')
            ++i;
        else if (unit == '[' && (depth == 0 || (flags & LRE_FLAG_UNICODE_SETS)))
            ++depth;
        else if (unit == ']' && depth > 0)
            --depth;
        else if (depth == 0 && unit == '(' && i + 2 < pattern.size() && pattern[i + 1] == '?' &&
                 View{"ims-"}.contains(pattern[i + 2]))
            return true;
    }
    return false;
}

std::string encode_pattern(View pattern, int flags) {
    if (unicode(flags)) return std::string{pattern};
    // Non-Unicode expressions quantify individual UTF-16 code units. libregexp
    // expects each surrogate in CESU-8 in this mode, even inside a character class.
    std::string output;
    output.reserve(pattern.size());
    for (std::size_t i = 0; i < pattern.size(); ++i) {
        if (static_cast<unsigned char>(pattern[i]) < 0xF0) {
            output += pattern[i];
            continue;
        }
        for (const auto unit : lapilli::text::to_utf16(pattern.substr(i, 4))) {
            output += static_cast<char>(0xE0 | (unit >> 12));
            output += static_cast<char>(0x80 | ((unit >> 6) & 0x3F));
            output += static_cast<char>(0x80 | (unit & 0x3F));
        }
        i += 3;
    }
    return output;
}
} // namespace anatomia::js::syntax
