// Domain: supply-verify
#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace anatomia::supply {

// Expand Japanese task terms into Latin tokens for identifier matching.
[[nodiscard]] std::vector<std::string> latin_tokens_for_katakana(std::string_view text);

} // namespace anatomia::supply
