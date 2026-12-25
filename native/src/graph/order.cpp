#include "graph/order.hpp"

#include "common/js/text.hpp"

#include <stdexcept>
#include <utility>

namespace anatomia::graph::detail {
int compare(std::string_view left, std::string_view right) {
    if (left == right) return 0;
    const auto order = js::locale_compare(left, right);
    if (!order) throw std::runtime_error(std::string(js::to_string(order.error())));
    return *order;
}
std::string lower(std::string_view text) {
    auto result = js::to_lower(text);
    if (!result) throw std::runtime_error(std::string(js::to_string(result.error())));
    return std::move(*result);
}
} // namespace anatomia::graph::detail
