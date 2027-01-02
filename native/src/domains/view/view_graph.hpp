#pragma once

#include "common/types.hpp"

#include <cstddef>
#include <optional>
#include <span>
#include <string_view>

namespace anatomia::domains {

// The part of a display node that the aggregation reads. The caller owns the text, so this layer
// needs nothing of the display graph.
struct UnitGraphNode {
    std::string_view id;
    std::string_view group;
    std::optional<std::string_view> color;
    std::string_view name;
};
struct UnitGraphEdge {
    std::string_view from;
    std::string_view to;
};

// Collapse the functions of a domain into one node per feature unit and weighted pairs between
// the units. Only the max_units largest units stay, and no pair leads to another one. Object keys
// are in insertion order: the caller orders them for output.
[[nodiscard]] Json aggregate_domain_units(std::span<const AnchorId> implementors,
                                          std::span<const UnitGraphNode> nodes,
                                          std::span<const UnitGraphEdge> edges,
                                          std::size_t max_units);

} // namespace anatomia::domains
