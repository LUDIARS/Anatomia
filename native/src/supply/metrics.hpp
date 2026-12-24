// Domain: supply-verify
#pragma once

#include "common/types.hpp"
#include "supply/error.hpp"

#include <lapilli/ordered.hpp>

#include <array>
#include <cstddef>
#include <string>
#include <vector>

namespace anatomia::graph {
struct CodeGraphQuery;
} // namespace anatomia::graph

namespace anatomia::supply {

// The seven graph measurements associated with one anchor.
struct NodeMetrics {
    AnchorId anchor;
    std::size_t domain_overlap = 0;
    std::size_t shared_state_fan_in = 0;
    std::size_t cross_domain_depth = 0;
    std::size_t cyclomatic = 0;
    std::size_t fan_in = 0;
    std::size_t fan_out = 0;
    std::size_t coupling = 0;
};

using DomainMembership = lapilli::OrderedMap<std::string, std::vector<AnchorId>>;

enum class MetricKey {
    DomainOverlap,
    SharedStateFanIn,
    CrossDomainDepth,
    Cyclomatic,
    FanIn,
    FanOut,
    Coupling
};
inline constexpr std::array kMetricKeys{MetricKey::DomainOverlap,
                                        MetricKey::SharedStateFanIn,
                                        MetricKey::CrossDomainDepth,
                                        MetricKey::Cyclomatic,
                                        MetricKey::FanIn,
                                        MetricKey::FanOut,
                                        MetricKey::Coupling};

// Measure graph nodes using domain membership and a bounded traversal depth.
[[nodiscard]] SupplyResult<std::vector<NodeMetrics>> compute_metrics(
    const graph::CodeGraphQuery& graph, const DomainMembership& membership = DomainMembership{},
    std::size_t max_depth = 16);

} // namespace anatomia::supply
