#include "graph/order.hpp"

#include "common/js/text.hpp"

#include <utility>

namespace anatomia::graph::detail {
namespace {
GraphError text_error(js::TextError error) {
    switch (error) {
        case js::TextError::InvalidEncoding: return GraphError::InvalidEncoding;
        case js::TextError::ResourceLimit: return GraphError::ResourceLimit;
        case js::TextError::CollationFailed: return GraphError::CollationFailed;
    }
    std::unreachable();
}
} // namespace

Expected<int, GraphError> compare(std::string_view left, std::string_view right) {
    const auto order = js::locale_compare(left, right);
    if (!order) return Unexpected{text_error(order.error())};
    return *order;
}

Expected<std::string, GraphError> lower(std::string_view text) {
    auto result = js::to_lower(text);
    if (!result) return Unexpected{text_error(result.error())};
    return std::move(*result);
}
} // namespace anatomia::graph::detail
