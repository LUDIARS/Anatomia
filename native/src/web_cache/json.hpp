#pragma once

#include "web_cache/types.hpp"

#include <string>
#include <string_view>
#include <vector>

namespace anatomia::web_cache {

// Records as JSON.stringify writes them: the same keys in the same order.
[[nodiscard]] Json encode(const SourceRef& ref);
[[nodiscard]] Json encode(const knowledge::DomainCorrespondenceQuery& query);
[[nodiscard]] Json encode(const BusinessDomainView& view);
[[nodiscard]] Json encode(const ProgramDomainView& view);

template <class T>
[[nodiscard]] Json encode(const std::vector<T>& values) {
    auto list = Json::array();
    for (const auto& value : values) list.push_back(encode(value));
    return list;
}
// Absent values are null, not left out.
template <class T>
[[nodiscard]] Json nullable(const std::optional<T>& value) {
    return value ? Json(*value) : Json(nullptr);
}

} // namespace anatomia::web_cache
