#include "json_order.hpp"

#include <lapilli/text.hpp>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string_view>
#include <utility>
#include <vector>

namespace anatomia::cache {
namespace {
constexpr std::string_view kMarker = "\\u0000";
constexpr auto kUnitWidth = kMarker.size();

std::uint16_t hex_unit(std::string_view digits) {
    std::uint16_t unit = 0;
    const auto* end = digits.data() + digits.size();
    const auto result = std::from_chars(digits.data(), end, unit, 16);
    return result.ec == std::errc{} && result.ptr == end ? unit : 0;
}

std::uint16_t escaped_unit(std::string_view text) {
    if (text.size() < kUnitWidth || !text.starts_with("\\u")) return 0;
    return hex_unit(text.substr(2, 4));
}

// Only inspect whole escapes. The lexer still handles all syntax, paired surrogates,
// invalid hex digits and UTF-8. A literal backslash consumes both of its source bytes.
std::size_t escape_width(std::string_view rest) {
    const auto first = escaped_unit(rest);
    if (first >= 0xd800 && first <= 0xdbff) {
        const auto next = escaped_unit(rest.substr(kUnitWidth));
        if (next >= 0xdc00 && next <= 0xdfff) return 2 * kUnitWidth;
    }
    if (first >= 0xd800 && first <= 0xdfff) return kUnitWidth;
    return std::min<std::size_t>(2, rest.size());
}

// First pass: a same-size grammar probe, never used as data. Second pass: reserve
// NUL + four lowercase digits for each lone unit AND for an actual escaped NUL.
// Raw NUL is forbidden, so the mapping is injective, including for object keys.
enum class Phase { Validate, Preserve };

// The only rewritten tokens are six-byte Unicode escapes. Never interpret literal backslashes.
std::optional<std::string> protect_units(std::string_view text, Phase phase) {
    const auto extra =
        phase == Phase::Preserve ? lapilli::checked_multiply(text.size() / kUnitWidth, 4) : 0;
    const auto capacity = lapilli::checked_add(text.size(), extra);
    std::string output;
    if (capacity > output.max_size()) return std::nullopt;
    output.reserve(text.size());
    bool found = false;
    auto rest = text;
    while (!rest.empty()) {
        const auto pos = rest.find('\\');
        if (pos == rest.npos) break;
        output.append(rest.substr(0, pos));
        rest.remove_prefix(pos);
        const auto width = escape_width(rest);
        const bool lone = width == kUnitWidth;
        if (lone || (phase == Phase::Preserve && rest.starts_with(kMarker))) {
            found = true;
            output.append(kMarker);
            if (phase == Phase::Preserve)
                output.append(lapilli::text::ascii_lower(rest.substr(2, 4)));
            rest.remove_prefix(kUnitWidth);
        } else {
            output.append(rest.substr(0, width));
            rest.remove_prefix(width);
        }
    }
    if (!found) return std::nullopt;
    output.append(rest);
    if (output.size() > capacity) return std::nullopt;
    return output;
}

std::u16string owned_text(std::string_view bytes, bool tagged) {
    if (!tagged) return lapilli::text::to_utf16(bytes);
    std::u16string result;
    while (!bytes.empty()) {
        const auto marker = bytes.find('\0');
        result += lapilli::text::to_utf16(bytes.substr(0, marker));
        if (marker == bytes.npos) break;
        bytes.remove_prefix(marker + 1);
        // Every internal NUL was emitted with its four digits by protect_units.
        result.push_back(static_cast<char16_t>(hex_unit(bytes.substr(0, 4))));
        bytes = bytes.substr(4);
    }
    return result;
}

// Lapilli escapes each internal NUL as \u0000. Skip escaped backslashes here too.
std::string wire_text(std::string_view encoded) {
    std::string output;
    while (!encoded.empty()) {
        const auto pos = encoded.find('\\');
        if (pos == encoded.npos) break;
        output.append(encoded.substr(0, pos));
        encoded.remove_prefix(pos);
        if (encoded.starts_with(kMarker)) {
            output.append("\\u");
            output.append(encoded.substr(kUnitWidth, 4));
            encoded = encoded.substr(kUnitWidth + 4);
        } else {
            output.append(encoded.substr(0, 2));
            encoded = encoded.substr(2);
        }
    }
    output.append(encoded);
    return output;
}

CacheError parse_error(lapilli::json::JsonErrorKind error) noexcept {
    using lapilli::json::JsonErrorKind;
    if (error == JsonErrorKind::too_deep) return CacheError::TooDeep;
    if (error == JsonErrorKind::too_large) return CacheError::TooLarge;
    return CacheError::Invalid;
}

constexpr std::size_t kMaxDepth = 256;
static_assert(lapilli::json::JsonLimits{}.max_depth == kMaxDepth);

// Do not recurse into a container beyond the wire budget or convert NaN to JSON null.
std::optional<CacheError> validation_error(const lapilli::Json& value, std::size_t depth) {
    if (value.is_string() && !lapilli::text::is_valid_utf8(value.get_ref<const std::string&>()))
        return CacheError::Invalid;
    if (value.is_number_float() && !std::isfinite(value.get<double>())) return CacheError::Invalid;
    if (value.is_binary() || value.is_discarded()) return CacheError::Invalid;
    if (!value.is_structured()) return std::nullopt;
    if (depth >= kMaxDepth) return CacheError::TooDeep;
    for (auto it = value.begin(); it != value.end(); ++it) {
        if (value.is_object() && !lapilli::text::is_valid_utf8(it.key()))
            return CacheError::Invalid;
        const auto error = validation_error(*it, depth + 1);
        if (error) return error;
    }
    return std::nullopt;
}

std::uint32_t index_of(std::string_view key) {
    constexpr auto kOrdinary = std::numeric_limits<std::uint32_t>::max();
    if (key.empty() || (key.size() > 1 && key.front() == '0')) return kOrdinary;
    std::uint32_t number = 0;
    const auto* end = key.data() + key.size();
    const auto parsed = std::from_chars(key.data(), end, number);
    return parsed.ec == std::errc{} && parsed.ptr == end ? number : kOrdinary;
}

void order_properties(lapilli::Json& value) {
    if (!value.is_structured()) return;
    for (auto& child : value) order_properties(child);
    if (!value.is_object()) return;

    const auto& members = value.get_ref<const lapilli::Json::object_t&>();
    if (std::ranges::is_sorted(members, {}, [](const auto& pair) { return index_of(pair.first); }))
        return;

    std::vector<lapilli::Json::iterator> keys;
    keys.reserve(value.size());
    for (auto it = value.begin(); it != value.end(); ++it) keys.push_back(it);
    std::stable_sort(keys.begin(), keys.end(), [](const auto& left, const auto& right) {
        return index_of(left.key()) < index_of(right.key());
    });
    // Keys are already unique. Appending avoids a linear lookup per key in ordered_json.
    auto sorted = lapilli::Json::object();
    auto& entries = sorted.get_ref<lapilli::Json::object_t&>();
    entries.reserve(keys.size());
    for (const auto& it : keys) entries.emplace_back(it.key(), std::move(*it));
    value = std::move(sorted);
}
} // namespace

// Apply JavaScript property enumeration recursively to arrays and nested objects.
lapilli::Json ordered_json(const lapilli::Json& input) {
    auto result = input;
    order_properties(result);
    return result;
}

Expected<CacheValue, CacheError> CacheValue::from_json(const lapilli::Json& input) noexcept {
    try {
        const auto error = validation_error(input, 0);
        if (error) return Unexpected{*error};
        return CacheValue(ordered_json(input), false);
    } catch (...) {
        return Unexpected{CacheError::Internal};
    }
}

CacheValue::CacheValue(lapilli::Json value, bool tagged)
    : value_(std::move(value)), tagged_(tagged) {}

Expected<CacheValue, CacheError> CacheValue::parse(
    std::string_view text, const lapilli::json::JsonLimits& requested) noexcept {
    try {
        auto limits = requested;
        limits.max_depth = std::min(limits.max_depth, kMaxDepth);
        if (text.size() > limits.max_bytes) return Unexpected{CacheError::TooLarge};
        if (text.starts_with("\xEF\xBB\xBF") || text.contains('\0') ||
            !lapilli::text::is_valid_utf8(text))
            return Unexpected{CacheError::Invalid};
        lapilli::json::JsonErrorKind error{};
        auto result = lapilli::json::try_parse(text, limits, nullptr, &error);
        if (result) {
            order_properties(*result);
            return CacheValue(std::move(*result), false);
        }
        if (error != lapilli::json::JsonErrorKind::invalid || !text.contains("\\u"))
            return Unexpected{parse_error(error)};
        {
            const auto probe = protect_units(text, Phase::Validate);
            if (!probe) return Unexpected{CacheError::Invalid};
            if (!lapilli::json::try_parse(*probe, limits, nullptr, &error))
                return Unexpected{parse_error(error)};
        }
        // Only the derived representation receives its exact storage budget. Its original
        // wire document passed the same byte, element and nesting checks as normal JSON.
        const auto internal = protect_units(text, Phase::Preserve);
        if (!internal) return Unexpected{CacheError::Internal};
        auto storage = limits;
        storage.max_bytes = internal->size();
        result = lapilli::json::try_parse(*internal, storage, nullptr, &error);
        if (!result) return Unexpected{parse_error(error)};
        order_properties(*result);
        return CacheValue(std::move(*result), true);
    } catch (const lapilli::json::JsonError& error) {
        return Unexpected{parse_error(error.kind())};
    } catch (...) {
        return Unexpected{CacheError::Internal};
    }
}

Expected<lapilli::Json, CacheError> CacheValue::as_json() const noexcept {
    try {
        if (!tagged_) return value_;
        const auto wire = stringify();
        lapilli::json::JsonErrorKind error{};
        auto result = lapilli::json::try_parse(
            wire, {.max_bytes = wire.size(), .max_elements = wire.size()}, nullptr, &error);
        if (!result)
            return Unexpected{error == lapilli::json::JsonErrorKind::invalid ? CacheError::NotUtf8
                                                                             : parse_error(error)};
        return std::move(*result);
    } catch (...) {
        return Unexpected{CacheError::Internal};
    }
}

std::string CacheValue::stringify(int indent) const {
    auto encoded = lapilli::json::stringify(value_, indent);
    if (!tagged_) return encoded;
    return wire_text(encoded);
}

std::string CacheValue::group_key(const std::string& field) const {
    const auto it = value_.find(field);
    if (it == value_.end()) return "undefined";
    if (!it->is_string()) return CacheValue(*it, tagged_).stringify();
    const auto& name = it->get_ref<const std::string&>();
    if (tagged_ || !name.contains('\0')) return name;
    // Untagged rows can contain real NULs too. Give them the same spelling as
    // protect_units so an unrelated split string cannot change a session's key.
    std::string key;
    for (const auto c : name) {
        key.push_back(c);
        if (c == '\0') key.append("0000");
    }
    return key;
}

std::u16string CacheValue::group_text(std::string_view key) { return owned_text(key, true); }

std::optional<std::u16string> CacheValue::text() const {
    if (!value_.is_string()) return std::nullopt;
    return owned_text(value_.get_ref<const std::string&>(), tagged_);
}

std::vector<std::u16string> CacheValue::keys() const {
    std::vector<std::u16string> names;
    if (value_.is_object())
        for (auto it = value_.begin(); it != value_.end(); ++it)
            names.push_back(owned_text(it.key(), tagged_));
    return names;
}

std::optional<CacheValue> CacheValue::member(std::u16string_view name) const {
    if (!value_.is_object()) return std::nullopt;
    for (auto it = value_.begin(); it != value_.end(); ++it)
        if (owned_text(it.key(), tagged_) == name) return CacheValue(*it, tagged_);
    return std::nullopt;
}

std::optional<CacheValue> CacheValue::element(std::size_t index) const {
    if (!value_.is_array() || index >= value_.size()) return std::nullopt;
    return CacheValue(value_.at(index), tagged_);
}
} // namespace anatomia::cache
