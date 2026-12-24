// Domain: domain-modeling
#pragma once

#include "domains/retune/error.hpp"
#include "domains/retune/types.hpp"

#include <lapilli/ordered.hpp>

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::domains::retune {

// Name the modules to move into one subdomain during a split.
struct DomainPartition {
    std::string name;
    std::string description;
    std::vector<std::string> modules;
};

// Borrow the matching module and its enclosing domain from the same taxonomy.
struct ModuleMatchView {
    DomainPlan& domain;
    ModulePlan& module;
};

// Escape special characters for a literal JavaScript regular expression fragment.
[[nodiscard]] std::string escape_regex(std::string_view text);
// Match direct children of the given directory in absolute and relative paths.
[[nodiscard]] std::string path_pattern_for_dir(std::string_view dir);
// Derive a stable identifier using NFKD and lowercase normalization.
[[nodiscard]] std::string kebab(std::string_view name);
// Create the first revision of an unassigned project taxonomy.
[[nodiscard]] Taxonomy empty_taxonomy(std::string_view project);

// References into domains and modules are invalidated when their vectors are rearranged.
[[nodiscard]] DomainPlan& find_or_create_domain(Taxonomy& taxonomy [[clang::lifetimebound]],
                                                std::string_view name,
                                                std::string_view description);
[[nodiscard]] ModulePlan& find_or_create_module(DomainPlan& domain [[clang::lifetimebound]],
                                                std::string_view name,
                                                std::string_view description);
// Insert a direct-child path pattern only once.
void add_dir(ModulePlan& module, std::string_view dir);
// Count assignments in first-seen domain/module order.
[[nodiscard]] Expected<lapilli::OrderedMap<std::string, std::size_t>, RetuneDiagnostic>
module_node_counts(const Taxonomy& taxonomy, std::span<const NodeSummary> nodes);
// Return the first module matching the normalized name across all domains.
[[nodiscard]] std::optional<ModuleMatchView> find_module(Taxonomy& taxonomy
                                                         [[clang::lifetimebound]],
                                                         std::string_view module_name);

// Keep modules omitted by the partition in the first subdomain.
[[nodiscard]] bool split_domain(Taxonomy& taxonomy, std::string_view domain_name,
                                std::span<const DomainPartition> partition);
// Merge at least two source modules without crossing domain boundaries.
[[nodiscard]] bool merge_modules(Taxonomy& taxonomy, std::string_view domain_name,
                                 std::string_view into, std::string_view description,
                                 std::span<const std::string> module_names);

} // namespace anatomia::domains::retune
