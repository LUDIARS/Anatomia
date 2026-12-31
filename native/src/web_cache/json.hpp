#pragma once

#include "entrypoints/types.hpp"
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
// An entry with the scenes that reach it.
[[nodiscard]] Json encode(const entrypoints::EntryPointSummary& entry,
                          const std::vector<std::string>& scene_ids);
[[nodiscard]] Json encode(const entrypoints::EntryPointNode& node);
[[nodiscard]] Json encode(const entrypoints::EntryPointEdge& edge);
[[nodiscard]] Json encode(const entrypoints::UnrootedSymbol& symbol);
[[nodiscard]] Json encode(const entrypoints::EntryPointDiagnostic& diagnostic);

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
