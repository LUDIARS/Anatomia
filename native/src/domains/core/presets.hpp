// Domain: domain-modeling
#pragma once

#include "common/expected.hpp"
#include "common/types.hpp"
#include "domains/core/error.hpp"

#include <lapilli/ordered.hpp>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::domains {

// Keep the original spelling until dispatch so unknown preset names remain diagnosable.
using PresetId = std::string;
enum class MatchBy { Name, Path };

// Ordered from least to most dependent.
struct LayerDependencyDirectionParams {
    std::vector<std::string> layers;
    EdgeKind kind = EdgeKind::Calls;
    MatchBy by = MatchBy::Name;
};

// The state and permitted caller are both selected by name.
struct StateAccessPathParams {
    std::string state_pattern;
    std::string allowed_caller_pattern;
};

// One directional prohibition between two node groups.
struct ForbiddenCallParams {
    std::string caller_pattern;
    std::string callee_pattern;
    EdgeKind kind = EdgeKind::Calls;
    MatchBy by = MatchBy::Name;
};

// A missing kind counts edges of all kinds.
struct CouplingCapParams {
    std::string target_pattern;
    std::optional<double> max_fan_in;
    std::optional<double> max_fan_out;
    std::optional<EdgeKind> kind;
    MatchBy by = MatchBy::Name;
};

// Absent scope includes all nodes.
struct NoCycleParams {
    std::optional<std::string> scope_pattern;
    std::optional<EdgeKind> kind;
    MatchBy by = MatchBy::Name;
};

// Both selectors are tags.
struct HotPathNoAllocParams {
    std::string hot_path_tag;
    std::string alloc_tag;
};

// Forbid edges from a lower to a higher layer.
[[nodiscard]] Predicate layer_dependency_direction(const LayerDependencyDirectionParams& params);

// Select state calls made from outside the permitted caller set.
[[nodiscard]] Predicate state_access_path(const StateAccessPathParams& params);

// Build a directional edge constraint.
[[nodiscard]] Predicate forbidden_call(const ForbiddenCallParams& params);

// Require at least one bound and combine the supplied limits.
[[nodiscard]] Expected<Predicate, DomainDiagnostic> coupling_cap(const CouplingCapParams& params);

// Restrict cycle checks by optional scope and edge kind.
[[nodiscard]] Predicate no_cycle(const NoCycleParams& params = NoCycleParams{});

// Forbid calls from hot-path nodes to allocation nodes.
[[nodiscard]] Predicate hot_path_no_alloc(const HotPathNoAllocParams& params);

using PresetFactory = Expected<Predicate, DomainDiagnostic> (*)(const Json&) noexcept;
extern const lapilli::OrderedMap<PresetId, PresetFactory> preset_factories;

// Decode the selected factory's JSON parameters at the configuration boundary.
[[nodiscard]] Expected<Predicate, DomainDiagnostic> build_preset_predicate(
    std::string_view preset, const Json& params) noexcept;

} // namespace anatomia::domains
