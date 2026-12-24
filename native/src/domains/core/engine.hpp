// Domain: domain-modeling
#pragma once

#include "common/expected.hpp"
#include "common/types.hpp"
#include "domains/core/error.hpp"

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::graph {
struct CodeGraphQuery;
} // namespace anatomia::graph

namespace anatomia::domains {

using TemplateResolver = std::function<Expected<std::vector<Violation>, DomainDiagnostic>(
    std::string_view template_id, const graph::CodeGraphQuery& graph, std::string_view rule_id)>;

// Options applied to the entire predicate tree, including nested template predicates.
struct EvaluateOptions {
    std::string rule_id = "<anonymous>";
    ViolationSeverity severity = ViolationSeverity::Error;
    TemplateResolver template_resolver;
    std::optional<std::string> repo_root;
};

// Resolve graph constraints and return violations separately from evaluation failures.
[[nodiscard]] Expected<std::vector<Violation>, DomainDiagnostic> evaluate_predicate(
    const Predicate& predicate, const graph::CodeGraphQuery& graph,
    const EvaluateOptions& options = EvaluateOptions{});

} // namespace anatomia::domains
