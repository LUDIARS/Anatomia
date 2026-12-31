#pragma once

#include <cstdint>

namespace anatomia::web_cache {

// Math.log2 of a positive count. The C library rounds some values the other way, and edge widths
// are printed with every digit.
[[nodiscard]] double js_log2(std::uint32_t count) noexcept;

} // namespace anatomia::web_cache
