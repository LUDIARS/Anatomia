#pragma once
#include "common/js/regex.hpp"

namespace anatomia::js::syntax {
// Validate Node flags and translate to the engine bitmask.
[[nodiscard]] Expected<int, RegexError> parse_flags(std::string_view flags);
// Format the Node 22 syntax diagnostic in canonical flag order.
[[nodiscard]] RegexError invalid(std::string_view pattern, int flags, std::string_view reason);
// Detect inline modifiers outside escaped text and character classes.
[[nodiscard]] bool has_modifiers(std::string_view pattern, int flags) noexcept;
// Encode non-Unicode pattern literals as UTF-16 units for libregexp.
[[nodiscard]] std::string encode_pattern(std::string_view pattern, int flags);
} // namespace anatomia::js::syntax
