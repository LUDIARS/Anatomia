#include "dynamic/wire_text.hpp"

#include <lapilli/text.hpp>

#include <algorithm>
#include <bit>
#include <limits>

namespace anatomia::dynamic::detail {
namespace {
constexpr std::string_view kHex = "0123456789abcdef";
constexpr std::string_view kZero = R"(\u0000)";
constexpr std::string_view kNumberChars = "-+0123456789eE.";

bool digit(char c) { return c >= '0' && c <= '9'; }

std::optional<unsigned> code_unit(std::string_view hex) {
    if (hex.size() != 4) return std::nullopt;
    unsigned value = 0;
    for (char c : hex) {
        const auto lower = c >= 'A' && c <= 'F' ? static_cast<char>(c - 'A' + 'a') : c;
        const auto n = kHex.find(lower);
        if (n == std::string_view::npos) return std::nullopt;
        value = value * 16U + static_cast<unsigned>(n);
    }
    return value;
}

std::optional<unsigned> escape(std::string_view text) {
    if (text.size() < 6 || !text.starts_with(R"(\u)")) return std::nullopt;
    return code_unit(text.substr(2, 4));
}

// Lapilli rejects numeric overflow. Only substitute tokens whose complete syntax
// is a decimal JSON number and which Lapilli cannot represent as a finite number.
bool digits(std::string_view& token) {
    const auto initial = token.size();
    while (!token.empty() && digit(token.front())) token.remove_prefix(1);
    return token.size() != initial;
}

bool overflow(std::string_view token) {
    if (token.size() < 5 ||
        (token.size() < 309 && token.find_first_of("eE") == std::string_view::npos))
        return false;
    auto rest = token;
    if (rest.starts_with('-')) rest.remove_prefix(1);
    if (rest.starts_with('0'))
        rest.remove_prefix(1);
    else if (!digits(rest))
        return false;
    if (rest.starts_with('.')) {
        rest.remove_prefix(1);
        if (!digits(rest)) return false;
    }
    if (rest.starts_with('e') || rest.starts_with('E')) {
        rest.remove_prefix(1);
        if (rest.starts_with('-') || rest.starts_with('+')) rest.remove_prefix(1);
        if (!digits(rest)) return false;
    }
    return rest.empty() && !lapilli::json::try_parse(token);
}

// Only escaped NUL can introduce a tag in a well-formed JSON string. Double every
// such literal first, including in keys. Preserve valid pairs for normal UTF-8 parsing.
bool quote_escape(std::string_view& text, std::string& out) {
    const auto unit = escape(text);
    if (!unit) {
        out.append(text.substr(0, 2));
        text.remove_prefix(std::min<std::size_t>(2, text.size()));
        return false;
    }
    if (*unit >= 0xd800 && *unit <= 0xdbff) {
        const auto low = escape(text.substr(6));
        if (low && *low >= 0xdc00 && *low <= 0xdfff) {
            out.append(text.substr(0, 12));
            text.remove_prefix(12);
            return false;
        }
    }
    const bool lone = *unit >= 0xd800 && *unit <= 0xdfff;
    if (lone || *unit == 0) out += kZero;
    if (lone) {
        // JSON.parse treats hex digits case-insensitively. Equivalent property
        // names must collide before parsing so the last value wins.
        for (const unsigned shift : {12U, 8U, 4U, 0U}) out += kHex.at((*unit >> shift) & 15U);
    } else {
        out.append(text.substr(0, 6));
    }
    text.remove_prefix(6);
    return lone;
}

std::optional<std::string> escape_specials(std::string_view text, std::size_t limit) {
    std::string out;
    bool inside = false;
    bool changed = false;
    while (!text.empty()) {
        if (out.size() > limit) return std::nullopt;
        const auto c = text.front();
        if (inside && c == '\\') {
            changed = quote_escape(text, out) || changed;
        } else if (!inside && (digit(c) || c == '-')) {
            const auto token = text.substr(0, text.find_first_not_of(kNumberChars));
            text.remove_prefix(token.size());
            if (overflow(token)) {
                out += c == '-' ? R"("\u0000-")" : R"("\u0000+")";
                changed = true;
            } else
                out += token;
        } else {
            if (c == '"') inside = !inside;
            out += c;
            text.remove_prefix(1);
        }
    }
    if (!changed || out.size() > limit) return std::nullopt;
    return out;
}

char octet(unsigned value) { return std::bit_cast<char>(static_cast<std::uint8_t>(value)); }
// Standard UTF-8 cannot carry a lone surrogate. Store just that unit as its
// three-byte WTF-8 sequence until wire_bytes writes the JSON escape.
std::optional<std::string> restore_string(std::string_view text) {
    std::string result;
    while (!text.empty()) {
        if (text.front() != '\0') {
            result += text.front();
            text.remove_prefix(1);
            continue;
        }
        text.remove_prefix(1);
        if (text.starts_with('\0')) {
            result += '\0';
            text.remove_prefix(1);
            continue;
        }
        const auto n = code_unit(text.substr(0, 4));
        if (!n || *n < 0xd800 || *n > 0xdfff) return std::nullopt;
        result += octet(0xed);
        result += octet(0x80U | ((*n >> 6U) & 63U));
        result += octet(0x80U | (*n & 63U));
        text.remove_prefix(4);
    }
    return result;
}

bool restore_scalar(Json& value) {
    const auto& text = value.get_ref<const std::string&>();
    if (text.size() == 2 && text.front() == '\0' && (text.back() == '+' || text.back() == '-')) {
        const auto inf = std::numeric_limits<double>::infinity();
        value = text.back() == '+' ? inf : -inf;
        return true;
    }
    auto decoded = restore_string(text);
    if (!decoded) return false;
    value = std::move(*decoded);
    return true;
}

bool restore(Json& root) {
    std::vector<Json*> pending{&root};
    while (!pending.empty()) {
        auto& item = *pending.back();
        pending.pop_back();
        if (item.is_string()) {
            if (!restore_scalar(item)) return false;
        } else if (item.is_object()) {
            Json rebuilt = Json::object();
            auto& entries = rebuilt.get_ref<Json::object_t&>();
            for (auto it = item.begin(); it != item.end(); ++it) {
                auto key = restore_string(it.key());
                if (!key) return false;
                entries.emplace_back(std::move(*key), std::move(*it));
            }
            item = std::move(rebuilt);
        }
        if (item.is_structured())
            for (auto& child : item) pending.push_back(&child);
    }
    return true;
}
} // namespace

std::optional<Json> read_wire(std::string_view utf8, const lapilli::json::JsonLimits& limits) {
    lapilli::json::JsonErrorKind error{};
    auto value = lapilli::json::try_parse(utf8, limits, nullptr, &error);
    if (value || error != lapilli::json::JsonErrorKind::invalid) return value;
    const auto rewritten = escape_specials(utf8, limits.max_bytes);
    if (!rewritten) return std::nullopt;
    auto result = lapilli::json::try_parse(*rewritten, limits);
    if (!result || !restore(*result)) return std::nullopt;
    return result;
}

std::string wire_bytes(const Json& value) {
    auto bytes = lapilli::json::stringify(value);
    if (bytes.find(octet(0xed)) == std::string::npos) return bytes;
    std::string out;
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        if (bytes.at(i) == octet(0xed) && bytes.size() - i >= 3) {
            const auto b = static_cast<unsigned char>(bytes.at(i + 1));
            const auto c = static_cast<unsigned char>(bytes.at(i + 2));
            if (b >= 0xa0 && b <= 0xbf && c >= 0x80 && c <= 0xbf) {
                const auto unit = 0xd000U | ((b & 63U) << 6U) | (c & 63U);
                out += R"(\ud)";
                out += kHex.at((unit >> 8U) & 15U);
                out += kHex.at((unit >> 4U) & 15U);
                out += kHex.at(unit & 15U);
                i += 2;
                continue;
            }
        }
        out += bytes.at(i);
    }
    return out;
}
} // namespace anatomia::dynamic::detail
