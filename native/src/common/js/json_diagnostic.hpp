#pragma once

#include <string>
#include <string_view>

namespace anatomia::js {

// Translate a syntax rejection to the Node 22 error text. Never produces a JSON value.
// The fallback is used when the text turns out to have no error that can be located.
[[nodiscard]] std::string json_syntax_error(std::string_view text, std::string_view fallback);

} // namespace anatomia::js
