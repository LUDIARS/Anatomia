#pragma once

#include "common/types.hpp"
#include "review/location.hpp"

#include <lapilli/ordered.hpp>

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace anatomia::core {
struct AnalysisContext;
} // namespace anatomia::core

namespace anatomia::review::detail {

// Resolve anchors to repository-relative locations. Borrows the context for one report.
class Locator {
public:
    explicit Locator(const core::AnalysisContext& ctx);
    // relative() with forward slashes.
    [[nodiscard]] std::string file(std::string_view path) const;
    // Rows are zero-based internally. A report counts from one and marks unknown anchors with 0.
    [[nodiscard]] ReviewLocation at(const AnchorId& anchor) const;
    [[nodiscard]] const CodeNode* node(const AnchorId& anchor) const;

private:
    std::string_view repo_;
    std::unordered_map<std::string_view, const CodeNode*> nodes_;
};

// File, line and name order shared by every list of locations.
[[nodiscard]] bool location_before(const ReviewLocation& left, const ReviewLocation& right);
// `a < b ? -1 : a > b ? 1 : 0` on JS strings.
[[nodiscard]] int compare(std::string_view left, std::string_view right);
// Array.sort() without a comparator.
void sort_text(std::vector<std::string>& values);
void sort_anchors(std::vector<AnchorId>& values);
// The end of slice(0, limit) for an array of the given size.
[[nodiscard]] std::size_t slice_end(std::size_t size, double limit);

// slice(0, limit)
template <class T>
[[nodiscard]] std::vector<T> take(std::vector<T> values, double limit) {
    const auto end = slice_end(values.size(), limit);
    values.erase(values.begin() + static_cast<std::ptrdiff_t>(end), values.end());
    return values;
}

} // namespace anatomia::review::detail
