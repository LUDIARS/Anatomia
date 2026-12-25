#pragma once

#include <string>
#include <string_view>

namespace anatomia::domains::retune::detail {

// Translate a syntax rejection to the Node 22 error text. Never produces a JSON value.
[[nodiscard]] std::string syntax_error(std::string_view text, std::string_view fallback);

} // namespace anatomia::domains::retune::detail
