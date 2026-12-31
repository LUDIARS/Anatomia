#include "domains/retune/grouping.hpp"

#include "common/js/regex.hpp"
#include "domains/core/assignment.hpp"
#include "domains/core/ontology.hpp"
#include "domains/retune/validation.hpp"

#include <lapilli/text.hpp>

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <utility>

namespace anatomia::domains::retune {
namespace {

using Owner = std::optional<ModuleAssignment>;

Expected<bool, RetuneDiagnostic> matches(std::string_view pattern, std::string_view input,
                                         bool path) {
    auto compiled = js::Regex::compile(pattern);
    if (!compiled) {
        // Only syntax errors have the literal fallback. Propagate execution and resource failures.
        if (compiled.error().code == js::RegexErrorCode::InvalidPattern) {
            return path ? input.find(pattern) != std::string_view::npos : input == pattern;
        }
        return Unexpected(RetuneDiagnostic{RetuneError::InvalidTaxonomy, compiled.error().message});
    }
    const auto result = compiled->test(input);
    if (!result) return Unexpected(RetuneDiagnostic{RetuneError::Analysis, result.error().message});
    return *result;
}

// A name match scores one and cannot improve a path match.
Expected<std::size_t, RetuneDiagnostic> name_score(const ModulePlan& module,
                                                   std::string_view name) {
    if (!module.names) return std::size_t{0};
    for (const auto& pattern : *module.names) {
        if (pattern.empty()) continue;
        const auto match = matches(pattern, name, false);
        if (!match) return Unexpected(match.error());
        if (*match) return std::size_t{1};
    }
    return std::size_t{0};
}

// Specificity is the length of the expression, not the length of the captured text.
Expected<std::size_t, RetuneDiagnostic> score(const ModulePlan& module, std::string_view path,
                                              std::string_view name) {
    std::size_t best = 0;
    for (const auto& pattern : module.paths) {
        if (pattern.empty()) continue;
        const auto match = matches(pattern, path, true);
        if (!match) return Unexpected(match.error());
        if (*match) best = std::max(best, lapilli::text::js_length(pattern));
    }
    if (!best) return name_score(module, name);
    return best;
}

// Strictly higher scores replace the first owner, preserving taxonomy order on ties.
Expected<Owner, RetuneDiagnostic> assign_validated(const Taxonomy& taxonomy, std::string_view path,
                                                   std::string_view name) {
    Owner winner;
    std::size_t best = 0;
    for (const auto& domain : taxonomy.domains) {
        for (const auto& module : domain.modules) {
            const auto candidate = score(module, path, name);
            if (!candidate) return Unexpected(candidate.error());
            if (*candidate > best) {
                best = *candidate;
                winner = ModuleAssignment{domain.name, module.name};
            }
        }
    }
    return winner;
}

} // namespace

// Emit each nonempty pattern separately so the resulting filters are alternatives.
std::vector<NodeFilter> module_membership_filters(const ModulePlan& module) {
    std::vector<NodeFilter> filters;
    for (const auto& path : module.paths) {
        if (!path.empty()) filters.emplace_back().path_pattern = path;
    }
    if (module.names) {
        for (const auto& name : *module.names) {
            if (!name.empty()) filters.emplace_back().name_pattern = name;
        }
    }
    return filters;
}

std::vector<NodeFilter> domain_membership_filters(const DomainPlan& domain) {
    std::vector<NodeFilter> filters;
    for (const auto& module : domain.modules) {
        std::ranges::move(module_membership_filters(module), std::back_inserter(filters));
    }
    return filters;
}

Expected<DomainDef, RetuneDiagnostic> domain_plan_to_def(const DomainPlan& domain) {
    if (const auto valid = assert_domain_definition_name(domain.name); !valid) {
        return Unexpected(RetuneDiagnostic{RetuneError::InvalidTaxonomy, valid.error().message});
    }
    return DomainDef{
        .name = domain.name,
        .description = domain.description,
        .role = std::nullopt,
        .preset_rules = {},
        .template_rules = {},
        .membership = domain_membership_filters(domain),
        .card_template = "Summarise the \"" + domain.name + "\" domain: " + domain.description,
        .source_definition = std::nullopt};
}

Expected<std::vector<DomainDef>, RetuneDiagnostic> taxonomy_to_domain_defs(
    const Taxonomy& taxonomy) {
    if (const auto valid = assert_taxonomy_domain_names(taxonomy); !valid)
        return Unexpected(valid.error());
    std::vector<DomainDef> definitions;
    for (const auto& domain : taxonomy.domains) {
        auto definition = domain_plan_to_def(domain);
        if (!definition) return Unexpected(definition.error());
        definitions.push_back(std::move(*definition));
    }
    return definitions;
}

Expected<Owner, RetuneDiagnostic> assign_node_to_module(const Taxonomy& taxonomy,
                                                        std::string_view path,
                                                        std::string_view name) {
    if (const auto valid = assert_taxonomy_domain_names(taxonomy); !valid)
        return Unexpected(valid.error());
    return assign_validated(taxonomy, path, name);
}

Expected<ModuleResolver, RetuneDiagnostic> module_resolver(Taxonomy taxonomy) {
    if (const auto valid = assert_taxonomy_domain_names(taxonomy); !valid)
        return Unexpected(valid.error());
    return ModuleResolver{
        [owned = std::move(taxonomy)](std::string_view path,
                                      std::string_view name) -> std::optional<std::string> {
            const auto match = assign_validated(owned, path, name);
            if (!match || !*match) return std::nullopt;
            return (*match)->module;
        }};
}

Expected<std::vector<NodeSummary>, RetuneDiagnostic> unassigned_nodes(
    const Taxonomy& taxonomy, std::span<const NodeSummary> nodes) {
    if (const auto valid = assert_taxonomy_domain_names(taxonomy); !valid)
        return Unexpected(valid.error());
    std::vector<NodeSummary> result;
    for (const auto& node : nodes) {
        const auto match = assign_validated(taxonomy, node.rel_path, node.name);
        if (!match) return Unexpected(match.error());
        if (!*match) result.push_back(node);
    }
    return result;
}

} // namespace anatomia::domains::retune
