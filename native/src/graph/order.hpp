#pragma once

#include "graph/error.hpp"

#include <algorithm>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace anatomia::graph::detail {
// ICU en-US supplies localeCompare order. JS default sorts use lapilli::text::JsLess.
[[nodiscard]] Expected<int, GraphError> compare(std::string_view left, std::string_view right);
// Locale-independent Unicode case conversion for substring and prefix queries.
[[nodiscard]] Expected<std::string, GraphError> lower(std::string_view text);

// Merge adjacent runs, choosing the left element on ties. A failed comparison
// stops the merge immediately and no partially ordered sequence escapes.
template <class T, class Earlier>
[[nodiscard]] Expected<std::vector<T>, GraphError> stable_order(std::vector<T> items,
                                                                Earlier earlier) {
    const auto size = items.size();
    if (size < 2) return items;
    std::vector<T> merged;
    merged.reserve(size);
    for (std::size_t width = 1; width < size; width *= 2) {
        merged.clear();
        while (merged.size() < size) {
            auto left = merged.size();
            const auto middle = std::min(left + width, size);
            auto right = middle;
            const auto end = std::min(middle + width, size);
            while (left < middle && right < end) {
                const auto take_right = earlier(items[right], items[left]);
                if (!take_right) return Unexpected{take_right.error()};
                merged.push_back(std::move(items[*take_right ? right++ : left++]));
            }
            while (left < middle) merged.push_back(std::move(items[left++]));
            while (right < end) merged.push_back(std::move(items[right++]));
        }
        items.swap(merged);
    }
    return items;
}
} // namespace anatomia::graph::detail
