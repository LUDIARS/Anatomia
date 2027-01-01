#pragma once

#include "common/expected.hpp"

#include <cstdint>
#include <string>
#include <string_view>

namespace anatomia::js {

// Distinguish malformed input from a failure of the fixed en-US collator.
enum class TextError : std::uint8_t { InvalidEncoding, ResourceLimit, CollationFailed };

// Stable diagnostic label with static storage.
[[nodiscard]] std::string_view to_string(TextError error) noexcept;

// UTF-8 in and out. The caller owns each input for the duration of the call.
// String.localeCompare(other, "en-US") returns -1, 0 or 1. For JS sort() without a
// comparator, use lapilli::text::js_compare instead (UTF-16 code unit order).
[[nodiscard]] Expected<int, TextError> locale_compare(std::string_view left,
                                                      std::string_view right) noexcept;

// Canonical composition.
[[nodiscard]] Expected<std::string, TextError> normalize_nfc(std::string_view input) noexcept;
// Canonical decomposition.
[[nodiscard]] Expected<std::string, TextError> normalize_nfd(std::string_view input) noexcept;
// Compatibility decomposition followed by canonical composition.
[[nodiscard]] Expected<std::string, TextError> normalize_nfkc(std::string_view input) noexcept;
// Compatibility decomposition.
[[nodiscard]] Expected<std::string, TextError> normalize_nfkd(std::string_view input) noexcept;

// String.toLowerCase uses locale-independent Unicode case mapping.
[[nodiscard]] Expected<std::string, TextError> to_lower(std::string_view input) noexcept;

// parseInt(text, 10): NaN without a leading number.
[[nodiscard]] double parse_int(std::string_view text);

} // namespace anatomia::js
