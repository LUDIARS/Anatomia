// Domain: domain-modeling
#pragma once

#include "domains/program/types.hpp"

#include <lapilli/ordered.hpp>

#include <array>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace anatomia::domains {

inline constexpr std::array<std::string_view, 4> kBuiltinLayers{"infrastructure", "domain",
                                                                "application", "presentation"};

// Keep the origin of dependency decisions so reports can explain which policy applies.
struct LayerPolicy {
    enum class Source { DeclaredAllow, DeclaredOrder, Builtin };
    Source source = Source::Builtin;
    std::vector<std::string> layers;
    std::optional<LayerPermissions> allow;
    // nullopt means a layer is unknown, which is distinct from a forbidden dependency.
    [[nodiscard]] std::optional<bool> allows(std::string_view from, std::string_view to) const;
};

// Prefer declared permissions, then declared order, then built-in ordering.
[[nodiscard]] LayerPolicy build_layer_policy(const ProgramDomainConfig& config);
// Collect built-in and configured names for declaration validation.
[[nodiscard]] lapilli::OrderedSet<std::string> known_layer_names(
    std::span<const ProgramLayerRule> layers);
// Check that layer names and policy references form a valid declaration.
[[nodiscard]] ProgramDomainResult<std::monostate> validate_layer_declaration(
    const ProgramDomainConfig& declaration, std::span<const ProgramLayerRule> layer_rules);

} // namespace anatomia::domains
