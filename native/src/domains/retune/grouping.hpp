// Domain: domain-modeling
#pragma once

#include "common/types.hpp"
#include "domains/retune/error.hpp"
#include "domains/retune/load_taxonomy.hpp"
#include "domains/retune/types.hpp"

#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::domains {
struct DomainDef;
} // namespace anatomia::domains

namespace anatomia::domains::retune {

// Identify the owning module inside its domain.
struct ModuleAssignment {
    std::string domain;
    std::string module;
};

// Expand path and name patterns to separate filters in source order.
[[nodiscard]] std::vector<NodeFilter> module_membership_filters(const ModulePlan& module);
// Concatenate the filters contributed by each module.
[[nodiscard]] std::vector<NodeFilter> domain_membership_filters(const DomainPlan& domain);
// Validate the domain name and derive a membership-only definition.
[[nodiscard]] Expected<DomainDef, RetuneDiagnostic> domain_plan_to_def(const DomainPlan& domain);
// Validate all domain names before deriving the definitions.
[[nodiscard]] Expected<std::vector<DomainDef>, RetuneDiagnostic> taxonomy_to_domain_defs(
    const Taxonomy& taxonomy);
// Choose the most specific path match, preserving the first match on ties.
[[nodiscard]] Expected<std::optional<ModuleAssignment>, RetuneDiagnostic> assign_node_to_module(
    const Taxonomy& taxonomy, std::string_view rel_path, std::string_view name);
// Own a validated taxonomy for repeated lookups from the web and graph views.
[[nodiscard]] Expected<ModuleResolver, RetuneDiagnostic> module_resolver(Taxonomy taxonomy);
// Return nodes without an owner in their original order.
[[nodiscard]] Expected<std::vector<NodeSummary>, RetuneDiagnostic> unassigned_nodes(
    const Taxonomy& taxonomy, std::span<const NodeSummary> nodes);

} // namespace anatomia::domains::retune
