#include "domains/core/detect.hpp"

#include "domains/core/assignment.hpp"
#include "domains/core/regex_source.hpp"
#include "graph/query.hpp"

#include <algorithm>
#include <format>
#include <map>

namespace anatomia::domains {
namespace {
using Filters = std::vector<NodeFilter>;
// Project all composite predicates onto their node filters in left-to-right order.
void collect_filters(const Predicate& predicate, Filters& out) {
    std::visit(
        [&]<class T>(const T& part) {
            if constexpr (std::is_same_v<T, Predicate::EdgeForbidden>) {
                out.push_back(part.from);
                out.push_back(part.to);
            } else if constexpr (requires { part.target; })
                out.push_back(part.target);
            else if constexpr (requires { part.scope; })
                out.push_back(part.scope);
            else if constexpr (requires { part.children; })
                for (const auto& child : part.children) collect_filters(child, out);
            else if constexpr (requires { part.child; }) {
                if (part.child) collect_filters(*part.child, out);
            }
        },
        predicate.value);
}
bool has_constraints(const NodeFilter& rule) {
    const auto specific = [](const auto& pattern) {
        return pattern && !pattern->empty() && *pattern != ".*";
    };
    return rule.kind || (rule.tags && !rule.tags->empty()) || specific(rule.path_pattern) ||
           specific(rule.name_pattern) || specific(rule.signature_shape_pattern);
}
std::map<AnchorId, const FunctionNode*> function_index(std::span<const FunctionNode> functions) {
    std::map<AnchorId, const FunctionNode*> index;
    for (const auto& fn : functions)
        if (fn.id) index[*fn.id] = &fn;
    return index;
}
using Owners = Expected<std::vector<AnchorId>, DomainDiagnostic>;
Expected<bool, DomainDiagnostic> is_member(const CodeNode& node, const Filters& filters,
                                           const FilterContext& context) {
    for (const auto& filter : filters) {
        if (!has_constraints(filter)) continue;
        const auto found = matches_filter(node, filter, context);
        if (!found || *found) return found;
    }
    return false;
}
Expected<std::monostate, DomainDiagnostic> append_matches(const TemplateRule& rule,
                                                          std::span<const FunctionNode> functions,
                                                          lapilli::OrderedSet<AnchorId>& ids) {
    for (const auto& fn : functions) {
        if (!fn.id) continue;
        const auto matched = match_template(rule, fn);
        if (!matched) return Unexpected(matched.error());
        if (*matched) ids.add(*fn.id);
    }
    return std::monostate{};
}
// Insert graph matches before positive templates, preserving the first occurrence of an anchor.
Owners collect_owners(const Filters& filters, const DomainDef& definition,
                      const graph::CodeGraphQuery& graph, std::span<const FunctionNode> functions,
                      const FilterContext& context) {
    lapilli::OrderedSet<AnchorId> ids;
    const auto by_id = function_index(functions);
    for (const auto& [id, original] : graph.raw().nodes) {
        auto node = original;
        const auto fn = by_id.find(id);
        if (fn != by_id.end() && fn->second->signature_shape)
            node.signature_shape = fn->second->signature_shape;
        const auto found = is_member(node, filters, context);
        if (!found) return Unexpected(found.error());
        if (*found) ids.add(id);
    }
    for (const auto& rule : definition.template_rules) {
        if (!rule.positive) continue;
        const auto added = append_matches(rule, functions, ids);
        if (!added) return Unexpected(added.error());
    }
    return ids.values();
}
} // namespace
Expected<DetectionResult, DomainDiagnostic> detect_domain(const DomainDef& definition,
                                                          const graph::CodeGraphQuery& graph,
                                                          std::span<const FunctionNode> functions,
                                                          const FilterContext& context) {
    const auto valid = assert_domain_definition_name(definition.name);
    if (!valid) return Unexpected(valid.error());
    DetectionResult result{definition.name,
                           definition.role.value_or(DomainRole::Semantic),
                           definition.description,
                           {},
                           {},
                           true};
    Filters filters;
    EvaluateOptions options;
    options.template_resolver = make_template_resolver(definition.template_rules, functions);
    options.repo_root = context.repo_root;
    std::size_t index = 0;
    for (const auto& cfg : definition.preset_rules) {
        if (!invalid_regex_params(&cfg.params).empty()) continue;
        const auto predicate = build_preset_predicate(cfg.preset, cfg.params);
        if (!predicate) return Unexpected(predicate.error());
        collect_filters(*predicate, filters);
        options.rule_id = std::format("{}/preset#{}", definition.name, index++);
        const auto violations = evaluate_predicate(*predicate, graph, options);
        if (!violations) return Unexpected(violations.error());
        result.violations.insert(result.violations.end(), violations->begin(), violations->end());
    }
    for (const auto& rule : definition.template_rules) {
        const auto prefix = definition.name + "/";
        const auto violations = evaluate_template(
            rule, functions, rule.id.starts_with(prefix) ? rule.id : prefix + rule.id);
        if (!violations) return Unexpected(violations.error());
        result.violations.insert(result.violations.end(), violations->begin(), violations->end());
    }
    if (definition.membership)
        filters.insert(filters.end(), definition.membership->begin(), definition.membership->end());
    auto ids = collect_owners(filters, definition, graph, functions, context);
    if (!ids) return Unexpected(ids.error());
    result.implementors = std::move(*ids);
    result.conforms = std::ranges::none_of(result.violations, [](const auto& item) {
        return item.severity == ViolationSeverity::Error;
    });
    return result;
}
Expected<std::vector<DetectionResult>, DomainDiagnostic> detect_domains(
    const DomainOntology& ontology, const graph::CodeGraphQuery& graph,
    std::span<const FunctionNode> functions, const FilterContext& context) {
    std::vector<DetectionResult> results;
    for (const auto& [name, definition] : ontology.domains) {
        auto result = detect_domain(definition, graph, functions, context);
        if (!result) return Unexpected(result.error());
        results.push_back(std::move(*result));
    }
    return results;
}
DetectionPartition partition_detection_results(std::span<const DetectionResult> results) {
    DetectionPartition partition;
    for (const auto& result : results)
        (is_semantic_detection_result(result) ? partition.domains : partition.policy_results)
            .push_back(result);
    return partition;
}
bool is_semantic_detection_result(const DetectionResult& result) noexcept {
    return result.role != DomainRole::Policy;
}
std::vector<DetectionResult> semantic_detection_results(std::span<const DetectionResult> results) {
    return partition_detection_results(results).domains;
}
Expected<std::monostate, DomainDiagnostic> assert_semantic_detection_result(
    const DetectionResult& result) {
    if (!is_semantic_detection_result(result))
        return Unexpected(DomainDiagnostic{
            DomainError::PolicyOwnership,
            "policy result \"" + result.domain + "\" cannot be used as semantic domain ownership"});
    return std::monostate{};
}
} // namespace anatomia::domains
