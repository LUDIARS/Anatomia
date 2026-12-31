#pragma once

#include <cmath>
#include <cstddef>

namespace anatomia::dynamic::detail {
// Array.slice(-n) keeps all entries for zero, NaN and a magnitude below one.
[[nodiscard]] inline std::size_t window_start(std::size_t size, double n) noexcept {
    const double start = std::trunc(-n);
    const double length = static_cast<double>(size);
    if (std::isnan(start) || start <= -length) return 0;
    if (start >= length) return size;
    return start < 0 ? size - static_cast<std::size_t>(-start) : static_cast<std::size_t>(start);
}
} // namespace anatomia::dynamic::detail
