#include "common/js/text.hpp"

#include <lapilli/js_math.hpp>
#include <lapilli/text.hpp>

#include <unicode/coll.h>
#include <unicode/locid.h>
#include <unicode/normalizer2.h>
#include <unicode/stringpiece.h>
#include <unicode/unistr.h>

#include <limits>
#include <memory>
#include <utility>

namespace anatomia::js {
namespace {
using Text = Expected<std::string, TextError>;
using Normalizer = const icu::Normalizer2* (*)(UErrorCode&);

Expected<icu::StringPiece, TextError> checked(std::string_view input) {
    const auto length = input.size();
    if (length > static_cast<std::size_t>(std::numeric_limits<std::int32_t>::max()))
        return Unexpected{TextError::ResourceLimit};
    if (!lapilli::text::is_valid_utf8(input)) return Unexpected{TextError::InvalidEncoding};
    return icu::StringPiece{input.empty() ? "" : input.data(), static_cast<std::int32_t>(length)};
}

Text utf8(const icu::UnicodeString& value) {
    if (value.isBogus()) return Unexpected{TextError::ResourceLimit};
    std::string output;
    value.toUTF8String(output);
    return output;
}

Text normalize(std::string_view input, Normalizer factory) noexcept {
    try {
        const auto text = checked(input);
        if (!text) return Unexpected{text.error()};
        UErrorCode status = U_ZERO_ERROR;
        const auto* normalizer = factory(status);
        if (U_FAILURE(status) || !normalizer) return Unexpected{TextError::ResourceLimit};
        const auto unicode = icu::UnicodeString::fromUTF8(*text);
        if (unicode.isBogus()) return Unexpected{TextError::ResourceLimit};
        const auto result = normalizer->normalize(unicode, status);
        if (U_FAILURE(status)) return Unexpected{TextError::ResourceLimit};
        return utf8(result);
    } catch (...) {
        return Unexpected{TextError::ResourceLimit};
    }
}
} // namespace

std::string_view to_string(TextError error) noexcept {
    switch (error) {
        case TextError::InvalidEncoding: return "InvalidEncoding";
        case TextError::ResourceLimit: return "ResourceLimit";
        case TextError::CollationFailed: return "CollationFailed";
    }
    return "UnknownTextError";
}

Expected<int, TextError> locale_compare(std::string_view left, std::string_view right) noexcept {
    try {
        const auto a = checked(left);
        if (!a) return Unexpected{a.error()};
        const auto b = checked(right);
        if (!b) return Unexpected{b.error()};
        UErrorCode status = U_ZERO_ERROR;
        // Opening an ICU collator for every pair would dominate the cost of sorting.
        thread_local const auto collator = [] {
            UErrorCode init = U_ZERO_ERROR;
            std::unique_ptr<icu::Collator> value{
                icu::Collator::createInstance(icu::Locale{"en-US"}, init)};
            if (U_FAILURE(init)) value.reset();
            return value;
        }();
        if (!collator) return Unexpected{TextError::CollationFailed};
        const auto order = collator->compareUTF8(*a, *b, status);
        if (U_FAILURE(status)) return Unexpected{TextError::CollationFailed};
        return static_cast<int>(order);
    } catch (...) {
        return Unexpected{TextError::ResourceLimit};
    }
}

Text normalize_nfc(std::string_view input) noexcept {
    return normalize(input, icu::Normalizer2::getNFCInstance);
}
Text normalize_nfd(std::string_view input) noexcept {
    return normalize(input, icu::Normalizer2::getNFDInstance);
}
Text normalize_nfkc(std::string_view input) noexcept {
    return normalize(input, icu::Normalizer2::getNFKCInstance);
}
Text normalize_nfkd(std::string_view input) noexcept {
    return normalize(input, icu::Normalizer2::getNFKDInstance);
}

Text to_lower(std::string_view input) noexcept {
    try {
        const auto text = checked(input);
        if (!text) return Unexpected{text.error()};
        auto unicode = icu::UnicodeString::fromUTF8(*text);
        return utf8(unicode.toLower(icu::Locale::getRoot()));
    } catch (...) {
        return Unexpected{TextError::ResourceLimit};
    }
}
double parse_int(std::string_view text) {
    const auto trimmed = lapilli::text::js_trim_start(text);
    const auto sign = trimmed.starts_with('+') || trimmed.starts_with('-') ? 1U : 0U;
    const auto end = trimmed.find_first_not_of("0123456789", sign);
    if (trimmed.size() == sign || end == sign) return std::numeric_limits<double>::quiet_NaN();
    return lapilli::js_math::js_to_number(std::string_view{trimmed}.substr(0, end));
}

} // namespace anatomia::js
