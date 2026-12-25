#pragma once

#include "common/types.hpp"

#include <algorithm>
#include <string_view>

namespace anatomia::graph::detail {
// The reference stays valid until another insertion into this ordered map.
template <class K, class V>
V& ensure(lapilli::OrderedMap<K, V>& map, const K& key) {
    if (auto* existing = map.get(key)) {
        return *existing;
    }
    map.set(key, V{});
    return *map.get(key);
}

// JS ignores null, missing and empty type names in an inference condition.
inline std::optional<std::string> nonempty(const OptionalNullable<std::string>& value) {
    if (const auto* text = std::get_if<std::string>(&value); text && !text->empty()) {
        return *text;
    }
    return std::nullopt;
}
// Check JS truthiness for an optional string.
inline bool present(const std::optional<std::string>& value) { return value && !value->empty(); }

// Normalize separators only. Locality compares the original lexical paths.
inline std::string slashes(std::string value) {
    std::ranges::replace(value, '\\', '/');
    return value;
}

// String ordering of edge kinds differs from the declaration order.
inline std::string_view kind_name(EdgeKind kind) {
    switch (kind) {
        case EdgeKind::Calls: return "calls";
        case EdgeKind::Depends: return "depends";
        case EdgeKind::Reads: return "reads";
        case EdgeKind::Writes: return "writes";
        case EdgeKind::Implements: return "implements";
        case EdgeKind::Overrides: return "overrides";
        case EdgeKind::Includes: return "includes";
    }
    return {};
}
} // namespace anatomia::graph::detail
